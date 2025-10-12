        #
        # interrupts and exceptions while in machine
        # mode come here.
        #
.globl machinevec
.align 4
machinevec:
        # Save S-mode sp temporarily in mscratch
        csrw mscratch, sp
        
        # Compute M-mode stack address
        # sp = &m_stack[(hartid + 1) + 4096] (top of stack for this hart)
        csrr sp, mhartid
        slli sp, sp, 12         # sp = hartid * 4096
        la t0, m_stack
        add sp, sp, t0          # sp = &m_stack[hartid * 4096]
        li t0, 4096
        add sp, sp, t0          # sp = top of M-mode stack for this hart
        
        # Allocate stack frame
        addi sp, sp, -256
        
        # Save caller-saved registers
        sd ra, 0(sp)
        csrr ra, mscratch       # Get original sp
        sd ra, 8(sp)            # Save original sp at offset 8
        sd gp, 16(sp)
        sd tp, 24(sp)
        sd t0, 32(sp)
        sd t1, 40(sp)
        sd t2, 48(sp)
        sd a0, 72(sp)
        sd a1, 80(sp)
        sd a2, 88(sp)
        sd a3, 96(sp)
        sd a4, 104(sp)
        sd a5, 112(sp)
        sd a6, 120(sp)
        sd a7, 128(sp)
        sd t3, 216(sp)
        sd t4, 224(sp)
        sd t5, 232(sp)
        sd t6, 240(sp)
        
        # Prepare arguments for machinetrap(mcause, target_hart)
        csrr a0, mcause         # arg0: mcause
        ld a1, 72(sp)           # arg1: target_hart (original a0 value)
        
        # Call C handler
        call machinetrap
        
        # If return value is non-zero, increment mepc by 4
        beqz a0, skip_mepc_inc
        csrr t0, mepc
        addi t0, t0, 4
        csrw mepc, t0
        
skip_mepc_inc:
        # Restore registers (except sp)
        ld ra, 0(sp)
        ld gp, 16(sp)
        ld tp, 24(sp)
        ld t0, 32(sp)
        ld t1, 40(sp)
        ld t2, 48(sp)
        ld a0, 72(sp)
        ld a1, 80(sp)
        ld a2, 88(sp)
        ld a3, 96(sp)
        ld a4, 104(sp)
        ld a5, 112(sp)
        ld a6, 120(sp)
        ld a7, 128(sp)
        ld t3, 216(sp)
        ld t4, 224(sp)
        ld t5, 232(sp)
        ld t6, 240(sp)
        
        # Restore original sp and t0 last
        ld sp, 8(sp)            # Restore original sp
        
        mret      
