# CombatTweaksNG hook stubs (GNU as, Intel syntax). Every stub is reached from the game through a
# near thunk (FF 25 <abs64>) and leaves through an absolute pointer slot filled in at install time.
# Stubs preserve every register the original instructions did not write.
        .intel_syntax noprefix
        .data
        .p2align 3
        .globl ng_slots
ng_slots:
# ---- slots (absolute addresses / config), filled by CombatTweaksNG.cpp ----
        .globl s_f02_ok, s_f02_fail, s_f11_cont, s_f11_take, s_f13_join, s_f13_model
        .globl s_f18g_cont, s_f18g_take, s_f18p_cont, s_f19_cont, s_f04_orig, s_f14_orig
        .globl s_f17b_orig, s_f17c_orig, s_f20_orig, s_f22_orig, s_f06_cont, s_f09_rate, s_f09_grey
        .globl s_rng, s_lkp_fn, s_f06_movss, s_f03_vt, s_f03_pool, s_f03_alloc, s_f03_ctor, s_f03_orig
s_f02_ok:     .quad 0
s_f02_fail:   .quad 0
s_f11_cont:   .quad 0
s_f11_take:   .quad 0
s_f13_join:   .quad 0
s_f13_model:  .quad 0
s_f18g_cont:  .quad 0
s_f18g_take:  .quad 0
s_f18p_cont:  .quad 0
s_f19_cont:   .quad 0
s_f04_orig:   .quad 0
s_f14_orig:   .quad 0
s_f17b_orig:  .quad 0
s_f17c_orig:  .quad 0
s_f20_orig:   .quad 0
s_f22_orig:   .quad 0
s_f06_cont:   .quad 0
s_lkp_fn:     .quad 0
s_f03_vt:     .quad 0
s_f03_pool:   .quad 0
s_f03_alloc:  .quad 0
s_f03_ctor:   .quad 0
s_f03_orig:   .quad 0
s_f09_rate:   .long 1000
s_f09_grey:   .byte 0
        .balign 4
s_rng:        .long 0x9E3779B9
s_f06_movss:  .long 1

        .globl ng_hits
        .p2align 3
ng_hits:      .fill 32, 8, 0

        .macro HIT n
        lock inc qword ptr [rip+ng_hits+8*\n]
        .endm

        .text
# F01 is a byte patch. F02: armed submarines (type 15) switch weapons like boats (type 5).
# site 0x16C91B8: cmp dword [rax+0xC28],5 / jne 0x16C9275   (13 bytes, jmp here)
        .globl st_f02
st_f02:
        HIT 0
        cmp dword ptr [rax+0xC28], 5
        je 1f
        cmp dword ptr [rax+0xC28], 0xF
        je 1f
        jmp qword ptr [rip+s_f02_fail]
1:      jmp qword ptr [rip+s_f02_ok]

# F04: submarine searchlights at any hour. Replaces call 0x3FBA30 (ecx = hour mask 0xF8003F).
        .globl st_f04
st_f04:
        HIT 1
        cmp dword ptr [rsi+0xC28], 0xF
        jne 1f
        mov ecx, 0xFFFFFF
1:      jmp qword ptr [rip+s_f04_orig]

# F09 colour: site 0x12CAE6A (9 bytes) -> call st_f09 / mov r8d,eax / nop.
# Out-of-sight flashing (interval == configured rate) uses grey colours 0x6F/0x70.
        .globl st_f09
st_f09:
        HIT 2
        cmp al, 1
        mov eax, 0x4F
        adc eax, 0
        cmp byte ptr [rip+s_f09_grey], 1      # CombatTweaksNG: 1 = no cop can see you -> grey
        je 2f
        cmp byte ptr [rip+s_f09_grey], 2      #                 2 = a cop can see you -> red/blue
        je 1f
        cmp ecx, dword ptr [rip+s_f09_rate]   #                 0 = the game decides
        jne 1f
2:      add eax, 0x20
1:      ret

# F11: police vehicles/boats without FLAG_LAW_ENFORCEMENT. site 0xE8A03E (9 bytes, jmp here)
# original: cmp dword [rax+0x57C],0 / js 0xE8A054   + accept when the "police dispatch" bool arg is set
        .globl st_f11
st_f11:
        HIT 3
        cmp dword ptr [rax+0x57C], 0
        js 1f
        cmp byte ptr [rsp+0xA8], 0
        jne 1f
        jmp qword ptr [rip+s_f11_cont]
1:      jmp qword ptr [rip+s_f11_take]

# F13 mode 1: only FBI2/SHERIFF2 carry straphangers. site 0xF14207 (8 bytes, jmp here)
        .globl st_f13m1
st_f13m1:
        HIT 4
        push rcx
        mov rcx, qword ptr [rip+s_f13_model]
        cmp dword ptr [rcx], eax
        pop rcx
        je 1f
        mov ebx, 3
        mov edx, 2
1:      jmp qword ptr [rip+s_f13_join]

# F14: four-man SWAT - also seat front passenger (seat 1) when the seated layout (2) is used.
# replaces call 0xD738D0(rcx, edx=seat, r8b, r9d, 5 stack args)
        .globl st_f14
st_f14:
        HIT 5
        cmp edx, 2
        jne 2f
        sub rsp, 0x78
        mov [rsp+0x50], rcx
        mov [rsp+0x58], rdx
        mov [rsp+0x60], r8
        mov [rsp+0x68], r9
        mov rax, [rsp+0xA0]
        mov [rsp+0x20], rax
        mov rax, [rsp+0xA8]
        mov [rsp+0x28], rax
        mov rax, [rsp+0xB0]
        mov [rsp+0x30], rax
        mov rax, [rsp+0xB8]
        mov [rsp+0x38], rax
        mov rax, [rsp+0xC0]
        mov [rsp+0x40], rax
        mov edx, 1
        call qword ptr [rip+s_f14_orig]
        mov rcx, [rsp+0x50]
        mov rdx, [rsp+0x58]
        mov r8,  [rsp+0x60]
        mov r9,  [rsp+0x68]
        add rsp, 0x78
2:      jmp qword ptr [rip+s_f14_orig]

# F15 / F08: suppress a call entirely.
        .globl st_ret_f08, st_ret_f15
st_ret_f08:
        HIT 6
        ret
st_ret_f15:
        HIT 18
        ret

# F16: random starting occupant. site 0xD70859 (7-byte nop) -> call st_f16 / mov ebx,eax
        .globl st_f16
st_f16:
        HIT 7
        push rcx
        push rdx
        movzx ecx, word ptr [rdi+0x308]
        xor eax, eax
        test ecx, ecx
        jz 1f
        mov eax, dword ptr [rip+s_rng]
        mov edx, eax
        shl edx, 13
        xor eax, edx
        mov edx, eax
        shr edx, 17
        xor eax, edx
        mov edx, eax
        shl edx, 5
        xor eax, edx
        mov dword ptr [rip+s_rng], eax
        xor edx, edx
        div ecx
        mov eax, edx
1:      pop rdx
        pop rcx
        ret

# F17B: dirt-road roadblocks - set descriptor bytes before call 0xF5D630.
        .globl st_f17b
st_f17b:
        HIT 8
        mov byte ptr [rdx+0x41], 1
        mov byte ptr [rdx+0x44], 1
        jmp qword ptr [rip+s_f17b_orig]

# F17C: reject water/surface nodes returned by call 0xF46750.
        .globl st_f17c
st_f17c:
        HIT 9
        sub rsp, 0x28
        call qword ptr [rip+s_f17c_orig]
        test rax, rax
        jz 1f
        test byte ptr [rax+0x24], 0x20
        jz 1f
        xor eax, eax
1:      add rsp, 0x28
        ret

# F18 gun path: site 0x16CEB23 (13 bytes, jmp here). Bullet-resistant flags replace the original test.
        .globl st_f18g
st_f18g:
        HIT 10
        mov rax, qword ptr [rdi+0x20]
        test dword ptr [rax+0x588], 0x1000
        jnz 1f
        test dword ptr [rax+0x58C], 0x1000000
        jnz 1f
        jmp qword ptr [rip+s_f18g_cont]
1:      jmp qword ptr [rip+s_f18g_take]

# F18 projectile path: site 0x16D130A (16 bytes, jmp here). Produces al = 0/1.
        .globl st_f18p
st_f18p:
        HIT 11
        mov rax, qword ptr [rdi+0x20]
        test dword ptr [rax+0x588], 0x1000
        jnz 1f
        test dword ptr [rax+0x58C], 0x1000000
        jnz 1f
        xor eax, eax
        jmp qword ptr [rip+s_f18p_cont]
1:      mov eax, 1
        jmp qword ptr [rip+s_f18p_cont]

# F19: ATV (vehicle type 3) police may dismount like bike riders. site 0xD68577 (6 bytes, jmp here)
        .globl st_f19
st_f19:
        HIT 12
        mov ecx, dword ptr [rdi+0xC28]
        cmp ecx, 3
        jne 1f
        mov ecx, 1
1:      jmp qword ptr [rip+s_f19_cont]

# F20: skip the hard-coded dispatch loadouts. All four call sites call the same give-loadout function.
        .globl st_f20_swat, st_f20_heli, st_f20_boat
st_f20_swat:
        HIT 13
        cmp edx, 0xC9705531
        je 9f
        jmp qword ptr [rip+s_f20_orig]
st_f20_heli:
        HIT 14
        cmp edx, 0x47E9948C
        je 9f
        cmp edx, 0xC9705531
        je 9f
        jmp qword ptr [rip+s_f20_orig]
st_f20_boat:
        HIT 15
        cmp edx, 0x17721F2F
        je 9f
        jmp qword ptr [rip+s_f20_orig]
9:      ret

# F22: roadblock ObjectModels lists without a traffic cone are still accepted when non-empty.
        .globl st_f22
st_f22:
        HIT 16
        push rdi
        sub rsp, 0x20
        mov rdi, rdx
        call qword ptr [rip+s_f22_orig]
        test eax, eax
        jnz 1f
        test rdi, rdi
        jz 1f
        cmp qword ptr [rdi], 0
        je 1f
        cmp word ptr [rdi+8], 0
        je 1f
        mov eax, 1
1:      add rsp, 0x20
        pop rdi
        ret

# F06 LKP refresh: site 0x12E1092 (10 bytes, jmp here). Calls LkpTick(wanted=rdi, playerPos=rbx),
# then re-executes orps / (movss|addss) / ucomiss and returns to 0x12E109C.
        .globl st_f06
st_f06:
        HIT 17
        push rax
        push rcx
        push rdx
        push r8
        push r9
        push r10
        push r11
        sub rsp, 0x90
        movdqu [rsp+0x20], xmm0
        movdqu [rsp+0x30], xmm1
        movdqu [rsp+0x40], xmm2
        movdqu [rsp+0x50], xmm3
        movdqu [rsp+0x60], xmm4
        movdqu [rsp+0x70], xmm5
        mov rcx, rdi
        mov rdx, rbx
        mov rax, rsp
        and rsp, -16
        push rax
        sub rsp, 0x28
        call qword ptr [rip+s_lkp_fn]
        add rsp, 0x28
        pop rsp
        movdqu xmm0, [rsp+0x20]
        movdqu xmm1, [rsp+0x30]
        movdqu xmm2, [rsp+0x40]
        movdqu xmm3, [rsp+0x50]
        movdqu xmm4, [rsp+0x60]
        movdqu xmm5, [rsp+0x70]
        add rsp, 0x90
        pop r11
        pop r10
        pop r9
        pop r8
        pop rdx
        pop rcx
        pop rax
        orps xmm2, xmm3
        cmp dword ptr [rip+s_f06_movss], 0
        je 1f
        movss xmm6, xmm2
        jmp 2f
1:      addss xmm6, xmm2
2:      ucomiss xmm6, xmm0
        jmp qword ptr [rip+s_f06_cont]

# F03 (experimental, cpast never finished it): give SubmarineChase's goto subtask a CTaskVehicleCombat child
# so armed subs/boats shoot. Replaces call <CTaskVehicleGoTo ctor>(rcx=mem, rdx=vehicle, r8, r9=0, [stack]=byte).
        .globl st_f03
st_f03:
        HIT 22
        sub rsp, 0x68
        mov [rsp+0x40], rcx
        mov [rsp+0x48], rdx
        mov [rsp+0x50], r8
        test r12, r12
        jz 8f
        mov r10, qword ptr [rip+s_f03_vt]
        test r10, r10
        jz 1f
        cmp qword ptr [r12], r10
        jne 8f
1:      cmp word ptr [r12+0x34], 0x179
        jne 8f
        test rdx, rdx
        jz 8f
        mov r11d, dword ptr [rdx+0xC28]
        cmp r11d, 5
        je 2f
        cmp r11d, 0xF
        jne 8f
2:      mov r10, qword ptr [rip+s_f03_pool]
        mov rcx, qword ptr [r10]
        test rcx, rcx
        jz 8f
        mov edx, 0xE0
        mov r8d, 0x10
        call qword ptr [rip+s_f03_alloc]
        test rax, rax
        jz 8f
        mov rcx, rax
        lea rdx, [r12+0xC0]
        xor r8d, r8d
        mov eax, 0x41A00000
        movd xmm3, eax
        call qword ptr [rip+s_f03_ctor]
        mov r9, rax
        lock inc qword ptr [rip+ng_hits+8*23]
        jmp 9f
8:      xor r9d, r9d
9:      mov rcx, [rsp+0x40]
        mov rdx, [rsp+0x48]
        mov r8,  [rsp+0x50]
        movzx r10d, byte ptr [rsp+0x90]
        mov byte ptr [rsp+0x20], r10b
        call qword ptr [rip+s_f03_orig]
        add rsp, 0x68
        ret
