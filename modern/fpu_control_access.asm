; SPDX-License-Identifier: GPL-3.0-or-later
; Test-only accessors: CRT _controlfp on x64 does not expose the x87 word.
PUBLIC Read_X87_Control
PUBLIC Write_X87_Control
.code
Read_X87_Control PROC
    fnstcw WORD PTR [rsp+8]
    movzx eax, WORD PTR [rsp+8]
    ret
Read_X87_Control ENDP
Write_X87_Control PROC
    mov WORD PTR [rsp+8], cx
    fldcw WORD PTR [rsp+8]
    ret
Write_X87_Control ENDP
END
