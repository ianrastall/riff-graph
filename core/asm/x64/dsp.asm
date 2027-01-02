; The sound engine's inner loops with AVX2, for MASM and the Windows x64 calling convention.
; Nothing is read or written outside what rg_dsp.h allows, and no instruction multiplies and adds in
; one step: every result is the same to the bit as that of the C in rg_dsp.c, which decides which is used.

.const
align 16
first   dd 0, 0, 1, 1, 2, 2, 3, 3               ; frame numbers, one for each side
fours   dd 4
half_   dd 0.5
threes  dd 1.5
unit    dd 34000000h                            ; 2^-23
quarter dd 0.25

.code

; void rg_mix_avx2(float *out /*rcx*/, const int16_t *in /*rdx*/, uint32_t frames /*r8d*/, float gain /*xmm3*/, float step /*stack*/)
; A leaf: only volatile registers, no stack.
rg_mix_avx2 PROC
        vmovss  xmm5, dword ptr [rsp + 40]
        xor     eax, eax                        ; frame
        mov     r8d, r8d
        mov     r9, r8
        and     r9, -4                          ; frames that fill whole blocks
        jz      tail
        vbroadcastss ymm4, xmm3
        vbroadcastss ymm5, xmm5
        vmovdqu ymm2, ymmword ptr first
        align   16
block:  vcvtdq2ps ymm0, ymm2
        vmulps  ymm0, ymm0, ymm5
        vaddps  ymm0, ymm0, ymm4                ; gain of each frame
        vpmovsxwd ymm1, xmmword ptr [rdx + rax * 4]
        vcvtdq2ps ymm1, ymm1
        vmulps  ymm1, ymm1, ymm0
        vaddps  ymm1, ymm1, ymmword ptr [rcx + rax * 8]
        vmovups ymmword ptr [rcx + rax * 8], ymm1
        vpbroadcastd ymm0, fours
        vpaddd  ymm2, ymm2, ymm0
        add     rax, 4
        cmp     rax, r9
        jb      block
        vzeroupper                              ; the low parts of ymm3 and ymm5 stay
tail:   cmp     rax, r8
        jae     done
        vxorps  xmm0, xmm0, xmm0
        vcvtsi2ss xmm0, xmm0, rax
        vmulss  xmm0, xmm0, xmm5
        vaddss  xmm0, xmm0, xmm3
        vshufps xmm0, xmm0, xmm0, 0
        vmovd   xmm1, dword ptr [rdx + rax * 4]
        vpmovsxwd xmm1, xmm1
        vcvtdq2ps xmm1, xmm1
        vmulps  xmm1, xmm1, xmm0
        vmovq   xmm2, qword ptr [rcx + rax * 8]
        vaddps  xmm1, xmm1, xmm2
        vmovlps qword ptr [rcx + rax * 8], xmm1
        inc     rax
        jmp     tail
done:   ret
rg_mix_avx2 ENDP

; Loads the four samples around one position and moves on to the next.
four MACRO into, high_half
        mov     rax, r9
        shr     rax, 32
IF high_half
        vmovhps into, into, qword ptr [rdx + rax * 2 - 2]
ELSE
        vmovq   into, qword ptr [rdx + rax * 2 - 2]
ENDIF
        add     r9, r10
ENDM

; void rg_interpolate_avx2(float *out /*rcx*/, const uint8_t *pcm /*rdx*/, uint32_t count /*r8d, a multiple of 8*/,
;                          uint64_t position /*r9*/, uint64_t step /*stack*/)
rg_interpolate_avx2 PROC FRAME
        sub     rsp, 104
        .allocstack 104
        vmovaps xmmword ptr [rsp], xmm6
        .savexmm128 xmm6, 0
        vmovaps xmmword ptr [rsp + 16], xmm7
        .savexmm128 xmm7, 16
        vmovaps xmmword ptr [rsp + 32], xmm8
        .savexmm128 xmm8, 32
        vmovaps xmmword ptr [rsp + 48], xmm9
        .savexmm128 xmm9, 48
        vmovaps xmmword ptr [rsp + 64], xmm10
        .savexmm128 xmm10, 64
        vmovaps xmmword ptr [rsp + 80], xmm11
        .savexmm128 xmm11, 80
        .endprolog
        mov     r10, qword ptr [rsp + 104 + 40]
        shr     r8d, 3
        jz      done
        vmovq   xmm8, r9                        ; ymm8: positions of the next four, ymm9: of the four after them
        lea     rax, [r9 + r10]
        vpinsrq xmm8, xmm8, rax, 1
        lea     rax, [r10 + r10]
        vmovq   xmm0, rax
        vpbroadcastq xmm0, xmm0
        vpaddq  xmm1, xmm8, xmm0
        vinserti128 ymm8, ymm8, xmm1, 1
        lea     rax, [r10 * 4]
        vmovq   xmm0, rax
        vpbroadcastq ymm0, xmm0
        vpaddq  ymm9, ymm8, ymm0
        vpaddq  ymm10, ymm0, ymm0               ; eight steps
        vbroadcastss ymm11, half_
        align   16
block:  four    xmm0, 0                         ; each is four 16-bit samples: a b c d
        four    xmm0, 1
        four    xmm1, 0
        four    xmm1, 1
        four    xmm2, 0
        four    xmm2, 1
        four    xmm3, 0
        four    xmm3, 1
        vinsertf128 ymm0, ymm0, xmm2, 1
        vinsertf128 ymm1, ymm1, xmm3, 1
        vshufps ymm2, ymm0, ymm1, 88h           ; a and b of all eight
        vshufps ymm3, ymm0, ymm1, 0DDh          ; c and d
        vpslld  ymm0, ymm2, 16
        vpsrad  ymm0, ymm0, 16
        vpsrad  ymm1, ymm2, 16
        vpslld  ymm2, ymm3, 16
        vpsrad  ymm2, ymm2, 16
        vpsrad  ymm3, ymm3, 16
        vcvtdq2ps ymm0, ymm0                    ; a
        vcvtdq2ps ymm1, ymm1                    ; b
        vcvtdq2ps ymm2, ymm2                    ; c
        vcvtdq2ps ymm3, ymm3                    ; d

        vpsrlq  ymm4, ymm8, 9                   ; where between b and c, 23 bits of it
        vpsrlq  ymm5, ymm9, 9
        vshufps ymm4, ymm4, ymm5, 88h
        vpermq  ymm4, ymm4, 0D8h
        vpslld  ymm4, ymm4, 9
        vpsrld  ymm4, ymm4, 9
        vcvtdq2ps ymm4, ymm4
        vbroadcastss ymm5, unit
        vmulps  ymm4, ymm4, ymm5                ; f
        vpaddq  ymm8, ymm8, ymm10
        vpaddq  ymm9, ymm9, ymm10

        vsubps  ymm5, ymm2, ymm0
        vmulps  ymm5, ymm5, ymm11               ; c1
        vsubps  ymm3, ymm3, ymm0
        vmulps  ymm3, ymm3, ymm11
        vsubps  ymm2, ymm1, ymm2
        vbroadcastss ymm6, threes
        vmulps  ymm2, ymm2, ymm6
        vaddps  ymm3, ymm3, ymm2                ; c3
        vsubps  ymm0, ymm0, ymm1
        vaddps  ymm0, ymm0, ymm5
        vsubps  ymm0, ymm0, ymm3                ; c2
        vmulps  ymm3, ymm3, ymm4
        vaddps  ymm0, ymm0, ymm3
        vmulps  ymm0, ymm0, ymm4
        vaddps  ymm0, ymm0, ymm5
        vmulps  ymm0, ymm0, ymm4
        vaddps  ymm0, ymm0, ymm1
        vmovups ymmword ptr [rcx], ymm0
        add     rcx, 32
        dec     r8d
        jnz     block
        vzeroupper
done:   vmovaps xmm6, xmmword ptr [rsp]
        vmovaps xmm7, xmmword ptr [rsp + 16]
        vmovaps xmm8, xmmword ptr [rsp + 32]
        vmovaps xmm9, xmmword ptr [rsp + 48]
        vmovaps xmm10, xmmword ptr [rsp + 64]
        vmovaps xmm11, xmmword ptr [rsp + 80]
        add     rsp, 104
        ret
rg_interpolate_avx2 ENDP

; Goes back one delay from the current frame, around the ring, to the place of echo `k`.
back MACRO k
        mov     r11d, r9d
        sub     r11d, dword ptr [r10 + k * 4]
        and     r11d, esi
        shl     r11, 5
ENDM

; void rg_gather_avx2(float *yr /*rcx*/, float *yi /*rdx*/, const float *xr /*r8*/, const float *xi /*r9*/,
;                     const float *hr, const float *hi, uint32_t count /*stack; a multiple of 8*/)
; A leaf: only volatile registers, no stack.
rg_gather_avx2 PROC
        mov     r10, qword ptr [rsp + 40]
        mov     r11, qword ptr [rsp + 48]
        mov     eax, dword ptr [rsp + 56]
        shl     rax, 2
        jz      done
        add     rcx, rax                        ; count up to 0 from the ends
        add     rdx, rax
        add     r8, rax
        add     r9, rax
        add     r10, rax
        add     r11, rax
        neg     rax
        align   16
block:  vmovups ymm0, ymmword ptr [r8 + rax]
        vmovups ymm1, ymmword ptr [r9 + rax]
        vmovups ymm2, ymmword ptr [r10 + rax]
        vmovups ymm3, ymmword ptr [r11 + rax]
        vmulps  ymm4, ymm0, ymm2
        vmulps  ymm5, ymm1, ymm3
        vsubps  ymm4, ymm4, ymm5
        vaddps  ymm4, ymm4, ymmword ptr [rcx + rax]
        vmovups ymmword ptr [rcx + rax], ymm4
        vmulps  ymm0, ymm0, ymm3
        vmulps  ymm1, ymm1, ymm2
        vaddps  ymm0, ymm0, ymm1
        vaddps  ymm0, ymm0, ymmword ptr [rdx + rax]
        vmovups ymmword ptr [rdx + rax], ymm0
        add     rax, 32
        jnz     block
        vzeroupper
done:   ret
rg_gather_avx2 ENDP

; float rg_dot_avx2(const float *a /*rcx*/, const float *b /*rdx*/, uint32_t count /*r8d*/)
; A leaf: only volatile registers, no stack.
rg_dot_avx2 PROC
        xor     eax, eax
        mov     r8d, r8d
        mov     r9, r8
        vxorps  xmm0, xmm0, xmm0
        vxorps  xmm1, xmm1, xmm1
        vxorps  xmm2, xmm2, xmm2
        vxorps  xmm3, xmm3, xmm3
        and     r9, -32
        jz      sums
        align   16
block:  vmovups ymm4, ymmword ptr [rcx + rax * 4]
        vmulps  ymm4, ymm4, ymmword ptr [rdx + rax * 4]
        vaddps  ymm0, ymm0, ymm4
        vmovups ymm5, ymmword ptr [rcx + rax * 4 + 32]
        vmulps  ymm5, ymm5, ymmword ptr [rdx + rax * 4 + 32]
        vaddps  ymm1, ymm1, ymm5
        vmovups ymm4, ymmword ptr [rcx + rax * 4 + 64]
        vmulps  ymm4, ymm4, ymmword ptr [rdx + rax * 4 + 64]
        vaddps  ymm2, ymm2, ymm4
        vmovups ymm5, ymmword ptr [rcx + rax * 4 + 96]
        vmulps  ymm5, ymm5, ymmword ptr [rdx + rax * 4 + 96]
        vaddps  ymm3, ymm3, ymm5
        add     rax, 32
        cmp     rax, r9
        jb      block
sums:   vaddps  ymm0, ymm0, ymm1
        vaddps  ymm2, ymm2, ymm3
        vaddps  ymm0, ymm0, ymm2
        vextractf128 xmm1, ymm0, 1
        vaddps  xmm0, xmm0, xmm1
        vhaddps xmm0, xmm0, xmm0                ; (0+1) (2+3)
        vhaddps xmm0, xmm0, xmm0
        vzeroupper
tail:   cmp     rax, r8
        jae     done
        vmovss  xmm1, dword ptr [rcx + rax * 4]
        vmulss  xmm1, xmm1, dword ptr [rdx + rax * 4]
        vaddss  xmm0, xmm0, xmm1
        inc     rax
        jmp     tail
done:   ret
rg_dot_avx2 ENDP

; void rg_butterflies_avx2(const float *xr /*rcx*/, const float *xi /*rdx*/, float *yr /*r8*/, float *yi /*r9*/,
;                          const float *wr, const float *wi, uint32_t half, uint32_t run /*stack; run a multiple of 8*/)
rg_butterflies_avx2 PROC FRAME
        push    rbx
        .pushreg rbx
        push    rsi
        .pushreg rsi
        push    rdi
        .pushreg rdi
        push    r12
        .pushreg r12
        push    r13
        .pushreg r13
        .endprolog
        mov     r10, qword ptr [rsp + 40 + 40]  ; cosines
        mov     r11, qword ptr [rsp + 40 + 48]  ; minus sines
        mov     esi, dword ptr [rsp + 40 + 56]  ; groups to do
        mov     edi, dword ptr [rsp + 40 + 64]
        mov     rbx, rsi
        imul    rbx, rdi
        shl     rbx, 2                          ; bytes from a to its partner, halfway along
        shl     rdi, 2                          ; bytes in a group
        xor     r12d, r12d                      ; the group's twiddle, in bytes
        test    esi, esi
        jz      done
        align   16
group:  vbroadcastss ymm4, dword ptr [r10 + r12]
        vbroadcastss ymm5, dword ptr [r11 + r12]
        xor     eax, eax
        align   16
block:  vmovups ymm0, ymmword ptr [rcx + rax]
        vmovups ymm1, ymmword ptr [rdx + rax]
        lea     r13, [rcx + rbx]
        vmovups ymm2, ymmword ptr [r13 + rax]
        vaddps  ymm3, ymm0, ymm2
        vsubps  ymm0, ymm0, ymm2                ; r
        vmovups ymmword ptr [r8 + rax], ymm3
        lea     r13, [rdx + rbx]
        vmovups ymm2, ymmword ptr [r13 + rax]
        vaddps  ymm3, ymm1, ymm2
        vsubps  ymm1, ymm1, ymm2                ; i
        vmovups ymmword ptr [r9 + rax], ymm3
        vmulps  ymm2, ymm0, ymm4
        vmulps  ymm3, ymm1, ymm5
        vsubps  ymm2, ymm2, ymm3                ; r c - i s
        lea     r13, [r8 + rdi]
        vmovups ymmword ptr [r13 + rax], ymm2
        vmulps  ymm0, ymm0, ymm5
        vmulps  ymm1, ymm1, ymm4
        vaddps  ymm0, ymm0, ymm1                ; r s + i c
        lea     r13, [r9 + rdi]
        vmovups ymmword ptr [r13 + rax], ymm0
        add     rax, 32
        cmp     rax, rdi
        jb      block
        add     rcx, rdi
        add     rdx, rdi
        lea     r8, [r8 + rdi * 2]
        lea     r9, [r9 + rdi * 2]
        add     r12, rdi
        dec     esi
        jnz     group
        vzeroupper
done:   pop     r13
        pop     r12
        pop     rdi
        pop     rsi
        pop     rbx
        ret
rg_butterflies_avx2 ENDP

END
