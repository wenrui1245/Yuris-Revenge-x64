; SPDX-License-Identifier: GPL-3.0-or-later
; Native equivalent of the control-word snapshot in src/cmathstuff.asm.
EXTERN FPU_FLAG:DWORD
PUBLIC set_control_word
.code
set_control_word PROC
    ; The caller provides 32 bytes of home space. This leaf changes no stack
    ; pointer or nonvolatile register, so it needs no unwind prologue.
    fwait
    fnstcw WORD PTR [rsp+8]
    fwait
    movzx eax, WORD PTR [rsp+8]
    mov DWORD PTR [FPU_FLAG], eax
    ret
set_control_word ENDP
END
