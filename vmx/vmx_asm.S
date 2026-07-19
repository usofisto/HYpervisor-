// SentinelHv — VT-x intrinsics (Intel syntax, x86-64, Windows x64 ABI)
// First arg in rcx, second in rdx. Return in rax.
// All functions return u8 (CF flag) except _vmcs_current (returns u64).

.intel_syntax noprefix

.text

// u8 _vmxon(u64 vmxon_phys)
.globl _vmxon
_vmxon:
    push rbp
    mov  rbp, rsp
    vmxon [rcx]
    setc al
    movzx eax, al
    pop rbp
    ret

// u8 _vmclear(u64 vmcs_phys)
.globl _vmclear
_vmclear:
    push rbp
    mov  rbp, rsp
    vmclear [rcx]
    setc al
    movzx eax, al
    pop rbp
    ret

// u8 _vmptrld(u64 vmcs_phys)
.globl _vmptrld
_vmptrld:
    push rbp
    mov  rbp, rsp
    vmptrld [rcx]
    setc al
    movzx eax, al
    pop rbp
    ret

// u8 _vmptrst(u64& vmcs_phys)  — stores current VMCS pointer to [rcx]
.globl _vmptrst
_vmptrst:
    push rbp
    mov  rbp, rsp
    vmptrst [rcx]
    setc al
    movzx eax, al
    pop rbp
    ret

// u8 _vmwrite(u64 field, u64 value)
.globl _vmwrite
_vmwrite:
    push rbp
    mov  rbp, rsp
    vmwrite rcx, rdx
    setc al
    movzx eax, al
    pop rbp
    ret

// u8 _vmread(u64 field, u64& value)
// field in rcx, pointer to u64 in rdx
.globl _vmread
_vmread:
    push rbp
    mov  rbp, rsp
    push rbx
    mov  rbx, rdx        // rbx = &value
    vmread rax, rcx      // rax = VMCS[rcx]
    mov  [rbx], rax      // *value = rax
    setc al
    movzx eax, al
    pop rbx
    pop rbp
    ret

// u8 _vmlaunch()
.globl _vmlaunch
_vmlaunch:
    push rbp
    mov  rbp, rsp
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    vmlaunch
    // if we reach here, vmlaunch failed
    setc al
    movzx eax, al
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    pop rbp
    ret

// u8 _vmresume()
.globl _vmresume
_vmresume:
    push rbp
    mov  rbp, rsp
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    vmresume
    // if we reach here, vmresume failed
    setc al
    movzx eax, al
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbx
    pop rbp
    ret

// u8 _vmxoff()
.globl _vmxoff
_vmxoff:
    push rbp
    mov  rbp, rsp
    vmxoff
    setc al
    movzx eax, al
    pop rbp
    ret

// u64 _vmcs_current()
// Reads current VMCS pointer via vmptrst into a local variable and returns it
.globl _vmcs_current
_vmcs_current:
    push rbp
    mov  rbp, rsp
    sub  rsp, 16
    vmptrst [rbp-8]
    mov  rax, [rbp-8]
    mov  rsp, rbp
    pop rbp
    ret
