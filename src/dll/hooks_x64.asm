option casemap:none

EXTERN OnGetRequiredSize:PROC
EXTERN OnRenderTooltip:PROC
EXTERN g_ret_get_required_size:QWORD
EXTERN g_ret_render_tooltip:QWORD

PUBLIC hook_get_required_size
PUBLIC hook_render_tooltip

.CODE

; ============================================================================
; Hook 1: CBitmapFont::GetRequiredSize (EU4 1.37 RVA 0x159EC30)
;   Entry: rcx = CBitmapFont* this, rdx = const std::string* text
;   Returns (potentially rewritten) const std::string* in rdx, then runs
;   the relocated 14-byte prologue and jumps to target + 14.
; ============================================================================
hook_get_required_size PROC
    pushfq
    push rax
    push rcx
    push rdx
    push r8
    push r9
    push r10
    push r11

    sub rsp, 88h
    movaps xmmword ptr [rsp+20h], xmm0
    movaps xmmword ptr [rsp+30h], xmm1
    movaps xmmword ptr [rsp+40h], xmm2
    movaps xmmword ptr [rsp+50h], xmm3
    movaps xmmword ptr [rsp+60h], xmm4
    movaps xmmword ptr [rsp+70h], xmm5

    ; rcx = font, rdx = text (already in rcx, rdx!)
    call OnGetRequiredSize
    ; rax = replacement const std::string* (or original rdx)
    mov qword ptr [rsp+88h+20h], rax   ; overwrite saved rdx on stack!

    movaps xmm0, xmmword ptr [rsp+20h]
    movaps xmm1, xmmword ptr [rsp+30h]
    movaps xmm2, xmmword ptr [rsp+40h]
    movaps xmm3, xmmword ptr [rsp+50h]
    movaps xmm4, xmmword ptr [rsp+60h]
    movaps xmm5, xmmword ptr [rsp+70h]
    add rsp, 88h

    pop r11
    pop r10
    pop r9
    pop r8
    pop rdx
    pop rcx
    pop rax
    popfq

    ; Relocated 14-byte prologue of 0x14159EC30:
    mov rax, rsp
    mov qword ptr [rax+10h], rbx
    push rbp
    push rsi
    push rdi
    push r12
    push r13

    jmp qword ptr [g_ret_get_required_size]
hook_get_required_size ENDP

; ============================================================================
; Hook 2: CBitmapFont::RenderTooltipOrButton (EU4 1.37 RVA 0x1596660)
;   Entry: rcx = CBitmapFont* this, [rsp+30h] = arg6 = const std::string* text
;   Calls OnRenderTooltip(rcx, [rsp_entry+30h]) and updates [rsp_entry+30h]
;   before executing the relocated 15-byte prologue and jumping to target + 15.
; ============================================================================
hook_render_tooltip PROC
    pushfq
    push rax
    push rcx
    push rdx
    push r8
    push r9
    push r10
    push r11

    sub rsp, 88h
    movaps xmmword ptr [rsp+20h], xmm0
    movaps xmmword ptr [rsp+30h], xmm1
    movaps xmmword ptr [rsp+40h], xmm2
    movaps xmmword ptr [rsp+50h], xmm3
    movaps xmmword ptr [rsp+60h], xmm4
    movaps xmmword ptr [rsp+70h], xmm5

    ; Entry rsp is rsp + 88h + 40h (8 pushes) = rsp + C8h.
    ; So arg6 [rsp_entry + 30h] is at [rsp + F8h].
    mov rdx, qword ptr [rsp+0F8h]
    call OnRenderTooltip
    mov qword ptr [rsp+0F8h], rax

    movaps xmm0, xmmword ptr [rsp+20h]
    movaps xmm1, xmmword ptr [rsp+30h]
    movaps xmm2, xmmword ptr [rsp+40h]
    movaps xmm3, xmmword ptr [rsp+50h]
    movaps xmm4, xmmword ptr [rsp+60h]
    movaps xmm5, xmmword ptr [rsp+70h]
    add rsp, 88h

    pop r11
    pop r10
    pop r9
    pop r8
    pop rdx
    pop rcx
    pop rax
    popfq

    ; Relocated 15-byte prologue of 0x141596660:
    mov qword ptr [rsp+10h], rbx
    mov qword ptr [rsp+20h], r9
    mov qword ptr [rsp+18h], r8

    jmp qword ptr [g_ret_render_tooltip]
hook_render_tooltip ENDP

END
