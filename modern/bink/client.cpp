// SPDX-License-Identifier: GPL-3.0-or-later
#include "bridge.h"
#include "video_planes.h"
#include "audio.h"
#include "wwfile.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <limits>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/cpu.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace LegacyBink {
namespace {

using Clock = std::chrono::steady_clock;

thread_local const char* lastError = "";

struct CodecDeleter {
    void operator()(AVCodecContext* codec) const { avcodec_free_context(&codec); }
};

using Codec = std::unique_ptr<AVCodecContext, CodecDeleter>;

Codec OpenCodec(const AVCodecParameters* parameters)
{
    const auto* decoder = avcodec_find_decoder(parameters->codec_id);
    if (!decoder) return {};
    Codec codec(avcodec_alloc_context3(decoder));
    if (!codec || avcodec_parameters_to_context(codec.get(), parameters) < 0) return {};
    // Bink has one video packet per frame. Decode in sequence without frame-thread delay.
    codec->thread_count = 1;
    if (avcodec_open2(codec.get(), decoder, nullptr) < 0) return {};
    return codec;
}

struct Movie : BinkInfo {
    std::unique_ptr<FileClass> file;
    int size{};
    int position{};
    AVIOContext* io{};
    AVFormatContext* input{};
    int videoIndex{-1};
    int audioIndex{-1};
    Codec videoCodec;
    Codec audioCodec;
    std::unique_ptr<Audio> audio;
    std::int64_t audioPosition{};
    std::int64_t audioStart{};
    AVPacket* packet{av_packet_alloc()};
    AVFrame* videoFrame{av_frame_alloc()};
    AVFrame* audioFrame{av_frame_alloc()};
    AVFrame* pixels{av_frame_alloc()};
    SwsContext* scaler{};
    AVPixelFormat cachedFormat{AV_PIX_FMT_NONE};
    std::uint64_t serial = 0;

    Clock::time_point start{};
    Clock::time_point pausedAt{};
    unsigned int startFrame{1};
    bool started{};
    bool paused{};
    bool failed{};

    ~Movie()
    {
        sws_freeContext(scaler);
        av_frame_free(&pixels);
        av_frame_free(&audioFrame);
        av_frame_free(&videoFrame);
        av_packet_free(&packet);
        avformat_close_input(&input);
        if (io) av_freep(&io->buffer);
        avio_context_free(&io);
    }

    static int Read(void* opaque, std::uint8_t* data, int bytes)
    {
        auto& movie = *static_cast<Movie*>(opaque);
        bytes = (std::min)(bytes, movie.size - movie.position);
        if (bytes == 0) return AVERROR_EOF;
        const int count = movie.file->Read(data, bytes);
        if (count <= 0 || count > bytes) return AVERROR(EIO);
        movie.position += count;
        return count;
    }

    static std::int64_t Seek(void* opaque, std::int64_t offset, int whence)
    {
        auto& movie = *static_cast<Movie*>(opaque);
        switch (whence & ~AVSEEK_FORCE) {
            case AVSEEK_SIZE: return movie.size;
            case SEEK_SET: break;
            case SEEK_CUR:
                if (offset < -movie.position || offset > movie.size - movie.position) return AVERROR(EINVAL);
                offset += movie.position;
                break;
            case SEEK_END:
                if (offset < -movie.size || offset > 0) return AVERROR(EINVAL);
                offset += movie.size;
                break;
            default: return AVERROR(EINVAL);
        }
        if (offset < 0 || offset > movie.size) return AVERROR(EINVAL);
        if (movie.file->Seek(static_cast<int>(offset), SEEK_SET) != offset) return AVERROR(EIO);
        movie.position = static_cast<int>(offset);
        return offset;
    }

    const char* Init(bool audioEnabled)
    {
        if (!file || !file->Is_Open() || (size = file->Size()) <= 0 || file->Seek(0, SEEK_SET) != 0) {
            return "Could not open the Bink movie stream.";
        }
        if (!packet || !videoFrame || !audioFrame || !pixels) return "Could not allocate Bink decoder state.";
        constexpr int bufferSize = 32 * 1024;
        auto* buffer = static_cast<std::uint8_t*>(av_malloc(bufferSize));
        if (!buffer) return "Could not allocate the Bink input buffer.";
        io = avio_alloc_context(buffer, bufferSize, 0, this, Read, nullptr, Seek);
        if (!io) {
            av_free(buffer);
            return "Could not allocate the Bink input stream.";
        }
        input = avformat_alloc_context();
        if (!input) return "Could not allocate the Bink format context.";
        input->pb = io;
        input->flags |= AVFMT_FLAG_CUSTOM_IO;
        input->format_whitelist = av_strdup("bink");
        if (!input->format_whitelist) return "Could not restrict the input format to Bink.";
        if (avformat_open_input(&input, nullptr, nullptr, nullptr) < 0) {
            return "Could not read the Bink movie header.";
        }
        videoIndex = av_find_best_stream(input, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (videoIndex < 0) return "The movie has no supported Bink video stream.";
        const auto& stream = *input->streams[videoIndex];
        const auto& video = *stream.codecpar;
        if (video.codec_id != AV_CODEC_ID_BINKVIDEO) return "The movie requires an unsupported Bink video decoder.";
        const auto rate = stream.avg_frame_rate;
        // The Bink demuxer reports one unit per video frame in stream.duration.
        if (stream.duration <= 0 || stream.duration >= (std::numeric_limits<unsigned int>::max)()
            || rate.num <= 0 || rate.den <= 0
            || 1000LL * rate.den / rate.num > (std::numeric_limits<int>::max)()
            || video.width <= 0 || video.height <= 0
            || av_image_check_size(video.width, video.height, 0, nullptr) < 0) {
            return "Invalid Bink dimensions, frame count, or frame rate.";
        }
        videoCodec = OpenCodec(&video);
        if (!videoCodec) return "Could not open the native Bink video decoder.";

        Width = video.width;
        Height = video.height;
        Frames = static_cast<unsigned int>(stream.duration);
        FrameNum = 1;
        FrameRate = rate.num;
        FrameRateDiv = rate.den;
        if (audioEnabled) {
            for (unsigned int index = 0; index < input->nb_streams; ++index) {
                const auto* parameters = input->streams[index]->codecpar;
                if (parameters->codec_type != AVMEDIA_TYPE_AUDIO) continue;
                audioCodec = OpenCodec(parameters);
                auto sink = std::make_unique<Audio>();
                if (audioCodec && sink->Open(audioCodec->sample_rate, audioCodec->ch_layout.nb_channels)) {
                    audioIndex = static_cast<int>(index);
                    sink->Pause(true);
                    audio = std::move(sink);
                }
                // Bink plays the first track by default; the others are alternate tracks.
                break;
            }
        }
        return nullptr;
    }

    bool Fail(const char* error)
    {
        lastError = error;
        failed = true;
        audio.reset();
        return false;
    }

    void DecodeAudio()
    {
        if (packet->pts != AV_NOPTS_VALUE) {
            audioPosition = av_rescale_q(packet->pts, input->streams[audioIndex]->time_base,
                AVRational{1, audioCodec->sample_rate});
        }
        int status = avcodec_send_packet(audioCodec.get(), packet);
        if (status >= 0) {
            while ((status = avcodec_receive_frame(audioCodec.get(), audioFrame)) >= 0) {
                const int samples = audioFrame->nb_samples;
                const auto skip = static_cast<int>(std::clamp(audioStart - audioPosition, std::int64_t{0},
                    static_cast<std::int64_t>(samples)));
                const bool submitted = skip == samples || audio->Submit(*audioFrame, skip);
                audioPosition += samples;
                av_frame_unref(audioFrame);
                if (!submitted) {
                    audio.reset();
                    return;
                }
            }
        }
        if (status != AVERROR(EAGAIN) || !audio->Commit()) audio.reset();
    }

    bool Decode(bool display)
    {
        while (av_read_frame(input, packet) >= 0) {
            const int stream = packet->stream_index;
            if (audio && stream == audioIndex) DecodeAudio();
            if (stream != videoIndex) {
                av_packet_unref(packet);
                continue;
            }

            const int sent = avcodec_send_packet(videoCodec.get(), packet);
            av_packet_unref(packet);
            if (sent < 0 || avcodec_receive_frame(videoCodec.get(), videoFrame) < 0) {
                return Fail("Could not decode the next Bink video frame.");
            }
            if (videoFrame->width != Width || videoFrame->height != Height) {
                return Fail("Unexpected dimensions in a Bink video frame.");
            }
            if (!display) av_frame_unref(videoFrame);
            else ++serial;
            cachedFormat = AV_PIX_FMT_NONE;
            return true;
        }
        return Fail("The Bink movie ended before its declared frame count.");
    }

    bool Due(double grace = 0) const
    {
        if (!started) return true;
        const auto elapsed = std::chrono::duration<double>(Clock::now() - start).count();
        return elapsed >= static_cast<double>(FrameNum - startFrame) * FrameRateDiv / FrameRate + grace;
    }

    const unsigned char* Pixels(AVPixelFormat format, int& pitch)
    {
        if (!videoFrame->data[0]) return nullptr;
        if (cachedFormat != format) {
            if (pixels->format != format || !pixels->data[0]) {
                av_frame_unref(pixels);
                pixels->format = format;
                pixels->width = Width;
                pixels->height = Height;
                if (av_frame_get_buffer(pixels, 32) < 0) return nullptr;
            }
            scaler = sws_getCachedContext(scaler, Width, Height, static_cast<AVPixelFormat>(videoFrame->format),
                Width, Height, format, SWS_BILINEAR, nullptr, nullptr, nullptr);
            if (!scaler) return nullptr;
            const auto* matrix = sws_getCoefficients(SWS_CS_ITU601);
            const int fullRange = videoFrame->color_range == AVCOL_RANGE_JPEG;
            if (sws_setColorspaceDetails(scaler, matrix, fullRange, matrix, 1, 0, 1 << 16, 1 << 16) < 0
                || sws_scale(scaler, videoFrame->data, videoFrame->linesize, 0, Height,
                    pixels->data, pixels->linesize) != Height) {
                return nullptr;
            }
            cachedFormat = format;
        }
        pitch = pixels->linesize[0];
        return pixels->data[0];
    }
};

} // namespace

BinkInfo* Open(std::unique_ptr<FileClass> file, bool audioEnabled)
{
    auto movie = std::make_unique<Movie>();
    movie->file = std::move(file);
    if (const auto* error = movie->Init(audioEnabled)) {
        lastError = error;
        return nullptr;
    }
    lastError = "";
    return movie.release();
}

void BinkClose(BinkInfo* info)
{
    delete static_cast<Movie*>(info);
}

void BinkSetVolume(BinkInfo* info, int volume)
{
    auto& movie = *static_cast<Movie*>(info);
    if (movie.audio) movie.audio->SetVolume(volume);
}

void BinkPause(BinkInfo* info, int pause)
{
    auto& movie = *static_cast<Movie*>(info);
    if (movie.paused == (pause != 0)) return;
    const auto now = Clock::now();
    movie.paused = pause != 0;
    if (movie.paused) {
        movie.pausedAt = now;
    } else if (movie.started) {
        movie.start += now - movie.pausedAt;
    }
    if (movie.audio) movie.audio->Pause(movie.paused || !movie.started);
}

void BinkGoto(BinkInfo* info, unsigned int frame)
{
    auto& movie = *static_cast<Movie*>(info);
    if (movie.failed) return;
    frame = std::clamp(frame, 1u, movie.Frames);
    if (movie.audio) {
        movie.audio->Pause(true);
        if (!movie.audio->Reset()) movie.audio.reset();
    }
    // FFmpeg's Bink demuxer rewinds on seek. Replay predictive frames with fresh decoders.
    if (av_seek_frame(movie.input, movie.videoIndex, 0, AVSEEK_FLAG_BACKWARD) < 0) {
        movie.Fail("Could not rewind the Bink movie.");
        return;
    }
    movie.videoCodec = OpenCodec(movie.input->streams[movie.videoIndex]->codecpar);
    if (!movie.videoCodec) {
        movie.Fail("Could not reset the native Bink video decoder.");
        return;
    }
    if (movie.audio) {
        movie.audioCodec = OpenCodec(movie.input->streams[movie.audioIndex]->codecpar);
        if (movie.audioCodec) {
            // The first packet can carry audio well ahead of the video. Keep only the
            // decoded samples at or after the new video position while replaying packets.
            movie.audioPosition = 0;
            movie.audioStart = av_rescale_q(frame - 1, movie.input->streams[movie.videoIndex]->time_base,
                AVRational{1, movie.audioCodec->sample_rate});
        } else {
            movie.audio.reset();
        }
    }
    av_frame_unref(movie.videoFrame);
    movie.cachedFormat = AV_PIX_FMT_NONE;
    movie.FrameNum = 1;
    movie.LastFrameNum = 0;
    movie.started = false;
    while (movie.FrameNum < frame && movie.Decode(false)) ++movie.FrameNum;
}

bool BinkAtEnd(BinkInfo* info)
{
    const auto& movie = *static_cast<Movie*>(info);
    // A removed audio endpoint can leave queued buffers pending indefinitely.
    return movie.failed || (movie.FrameNum > movie.Frames && !movie.paused && movie.Due()
        && (!movie.audio || !movie.audio->Pending() || movie.Due(1)));
}

int BinkWait(BinkInfo* info)
{
    const auto& movie = *static_cast<Movie*>(info);
    return movie.failed || movie.paused || movie.FrameNum > movie.Frames || !movie.Due();
}

bool BinkDoFrame(BinkInfo* info)
{
    auto& movie = *static_cast<Movie*>(info);
    if (movie.failed || movie.paused || movie.FrameNum > movie.Frames) return false;
    if (movie.FrameNum == movie.LastFrameNum) return true;
    if (!movie.Decode(true)) return false;
    if (!movie.started) {
        movie.start = Clock::now();
        movie.startFrame = movie.FrameNum;
        movie.started = true;
        if (movie.audio) movie.audio->Pause(false);
    }
    movie.LastFrameNum = movie.FrameNum;
    return true;
}

void BinkNextFrame(BinkInfo* info)
{
    if (info->FrameNum <= info->Frames && info->FrameNum == info->LastFrameNum) ++info->FrameNum;
}

const char* BinkGetError()
{
    return lastError;
}

bool Frame_Planes(BinkInfo* info, VideoPlanes& frame) noexcept
{
    if (!info) return false;
    const auto& movie = *static_cast<Movie*>(info);
    const auto* decoded = movie.videoFrame;
    // The shader matches swscale's x64 unscaled 4:2:0 -> RGB565 conversion.
    // Unusual strides or a different colour conversion path stay with swscale.
    if (!decoded || decoded->format != AV_PIX_FMT_YUV420P || decoded->width < 16 ||
        (decoded->width & 1) || (decoded->height & 1) || decoded->height <= 0 ||
        !(av_get_cpu_flags() & AV_CPU_FLAG_SSSE3)) return false;
    for (int i = 0; i < 3; ++i) {
        if (!decoded->data[i] || decoded->linesize[i] < (i == 0 ? decoded->width : decoded->width / 2)) return false;
        frame.data[i] = decoded->data[i];
        frame.pitch[i] = decoded->linesize[i];
    }
    frame.width = decoded->width;
    frame.height = decoded->height;
    frame.fullRange = decoded->color_range == AVCOL_RANGE_JPEG;
    frame.serial = movie.serial;
    return true;
}

const unsigned char* Frame_Pixels(BinkInfo* info, std::uint32_t format, int& pitch)
{
    auto& movie = *static_cast<Movie*>(info);
    switch (format) {
        case bgr32: return movie.Pixels(AV_PIX_FMT_BGRA, pitch);
        case rgb555: return movie.Pixels(AV_PIX_FMT_RGB555LE, pitch);
        case rgb565: return movie.Pixels(AV_PIX_FMT_RGB565LE, pitch);
        default: return nullptr;
    }
}

} // namespace LegacyBink
