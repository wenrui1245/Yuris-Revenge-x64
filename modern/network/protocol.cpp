// SPDX-License-Identifier: GPL-3.0-or-later
#include "protocol.h"
static_assert(sizeof(void*) == 8);
int Channel_Version(void)
{
    return NetworkProtocol::Version;
}
