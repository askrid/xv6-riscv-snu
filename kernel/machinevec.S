        #
        # interrupts and exceptions while in machine
        # mode come here.
        #
.globl machinevec
.align 4
machinevec:
        # Save S-mode sp in mscratch
        csrw mscratch, sp
        
        # Switch to M-mode stack
        # sp = &m_stack[hartid * 4096 + 4096]
        csrr sp, mhartid
        slli sp, sp, 12         # sp = hartid * 4096
        la t0, m_stack
        add sp, sp, t0
        li t0, 4096
        add sp, sp, t0          # sp = top of M-mode stack
        
        # Save registers using M-mode stack
        addi sp, sp, -256
        csrr t0, mscratch       # Get original sp
        sd t0, 0(sp)            # Save original sp
        sd t1, 8(sp)
        sd t2, 16(sp)
        sd t3, 24(sp)
        sd t4, 32(sp)
        sd t5, 40(sp)
        sd t6, 48(sp)
        sd a0, 56(sp)
        sd a1, 64(sp)
        
        # Check mcause to determine trap type
        csrr t0, mcause
        
        # Check if it's an ecall from S-mode (mcause == 9)
        li t1, 9
        beq t0, t1, handle_ecall
        
        # Check if it's a machine software interrupt (MSB set, code 3)
        li t1, 3
        andi t2, t0, 0xFF
        bne t2, t1, unknown_trap
        srli t2, t0, 63
        beqz t2, unknown_trap
        
handle_machine_swi:
        # Get current hart ID
        csrr t0, mhartid
        
        # Get pointer to this hart's IPI data
        la t1, m_ipi_page
        slli t2, t0, 6          # t2 = hartid * 64
        add t1, t1, t2          # t1 = &m_ipi_page.hart[hartid]
        
        # Check if pending > 0
        ld t2, 8(t1)            # Load pending
        blez t2, clear_spurious # If pending <= 0, spurious interrupt
        
        # Clear MSIP
        # CLINT_MSIP(hartid) = 0x2000000 + 4*hartid
        li t3, 0x2000000
        slli t4, t0, 2
        add t3, t3, t4
        sw zero, 0(t3)          # Clear MSIP
        
        # Increment cnt (no race - only this hart modifies its own cnt)
        ld t3, 0(t1)            # Load cnt
        addi t3, t3, 1          # Increment
        sd t3, 0(t1)            # Store back
        
        # Atomically decrement pending (other harts may be incrementing it)
        addi t4, t1, 8          # t4 = &pending
1:      lr.d t2, (t4)           # Load-reserved pending
        addi t2, t2, -1         # Decrement
        sc.d t3, t2, (t4)       # Store-conditional
        bnez t3, 1b             # Retry if another hart modified it
        
        # If still pending > 0, re-trigger MSIP for next interrupt
        bgtz t2, retrigger_msip
        
        j restore_and_return

retrigger_msip:
        # Re-set MSIP to deliver next pending interrupt
        csrr t0, mhartid
        li t1, 0x2000000
        slli t2, t0, 2
        add t1, t1, t2
        li t3, 1
        sw t3, 0(t1)            # Set MSIP again
        
        j restore_and_return

clear_spurious:
        # Spurious interrupt - just clear MSIP and return
        li t1, 0x2000000
        slli t2, t0, 2
        add t1, t1, t2
        sw zero, 0(t1)          # Clear MSIP
        j restore_and_return

handle_ecall:
        # Check command code in a1
        # MCMD_PING = 0, MCMD_PONG = 1
        ld t0, 64(sp)           # Load original a1 (command)
        bnez t0, handle_pong    # If not 0, must be pong
        
handle_ping:
        # Atomically increment pending counter
        ld t0, 56(sp)           # Load original a0 (target hart)
        la t1, m_ipi_page
        slli t2, t0, 6          # t2 = hart * 64
        add t1, t1, t2          # t1 = &m_ipi_page.hart[target_hart]
        addi t1, t1, 8          # t1 = &pending
        
        # Atomic pending++
1:      lr.d t2, (t1)           # Load-reserved pending
        addi t2, t2, 1          # Increment
        sc.d t3, t2, (t1)       # Store-conditional
        bnez t3, 1b             # Retry if another hart modified it
        
        # Set MSIP to trigger interrupt
        # If already set, the interrupt handler will re-trigger based on pending
        ld t0, 56(sp)           # Load target hart again
        li t1, 0x2000000
        slli t2, t0, 2
        add t1, t1, t2          # t1 = &CLINT_MSIP(target_hart)
        li t3, 1
        sw t3, 0(t1)            # Set MSIP
        
        # Increment mepc by 4
        csrr t0, mepc
        addi t0, t0, 4
        csrw mepc, t0
        j restore_and_return

handle_pong:
        # Read counter: m_ipi_page.hart[a0].cnt
        ld t0, 56(sp)           # Load original a0 (hart number)
        la t1, m_ipi_page
        slli t2, t0, 6          # t2 = hart * 64
        add t1, t1, t2          # t1 = &m_ipi_page.hart[hart]
        ld t3, 0(t1)            # Load counter
        sd t3, 56(sp)           # Store result to a0 slot
        
        # Increment mepc by 4
        csrr t0, mepc
        addi t0, t0, 4
        csrw mepc, t0
        j restore_and_return

unknown_trap:
        # Unknown trap - just return
        
restore_and_return:
        # Restore registers (except sp)
        ld t1, 8(sp)
        ld t2, 16(sp)
        ld t3, 24(sp)
        ld t4, 32(sp)
        ld t5, 40(sp)
        ld t6, 48(sp)
        ld a0, 56(sp)
        ld a1, 64(sp)
        
        # Restore original sp last
        ld t0, 0(sp)
        mv sp, t0
        
        mret      
