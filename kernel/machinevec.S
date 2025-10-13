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
        
handle_msi:
        # Get current hart ID
        csrr t0, mhartid
        
        # Get pointer to this hart's IPI data
        la t1, m_ipi_page
        slli t2, t0, 6          # t2 = hartid * 64
        add t1, t1, t2          # t1 = &m_ipi_page.hart[hartid]
        
        # Acquire lock for this hart (offset 16)
        addi t2, t1, 16         # t2 = &lock
        li t3, 1
1:      amoswap.d.aq t4, t3, (t2)  # Atomic swap with acquire semantics
        bnez t4, 1b             # If was locked (returned 1), retry
        
        # Lock acquired - critical section
        # Decrement pending
        ld t3, 8(t1)            # Load pending
        addi t3, t3, -1         # Decrement
        sd t3, 8(t1)            # Store back
        
        # Increment cnt
        ld t4, 0(t1)            # Load cnt
        addi t4, t4, 1          # Increment
        sd t4, 0(t1)            # Store back
        
        fence w, w

        # If still pending > 0, re-trigger MSIP for next interrupt
        bgtz t3, retrigger_msi
        
        # Clear MSIP and release lock
        csrr t0, mhartid
        li t2, 0x2000000
        slli t3, t0, 2
        add t2, t2, t3
        sw zero, 0(t2)          # Clear MSIP
        
        # Release lock
        sd zero, 16(t1)         # lock = 0
        j restore_and_return

retrigger_msi:
        # Re-set MSIP to deliver next pending interrupt
        csrr t0, mhartid
        li t2, 0x2000000
        slli t3, t0, 2
        add t2, t2, t3
        li t4, 1
        sw t4, 0(t2)            # Set MSIP again
        
        fence w, w
        
        # Release lock
        sd zero, 16(t1)         # lock = 0
        j restore_and_return

handle_ecall:
        # Check command code in a1
        # MCMD_PING = 0, MCMD_PONG = 1
        ld t0, 64(sp)           # Load original a1 (command)
        bnez t0, handle_pong    # If not 0, must be pong
        
handle_ping:
        # Get target hart's IPI data
        ld t0, 56(sp)           # Load original a0 (target hart)
        la t1, m_ipi_page
        slli t2, t0, 6          # t2 = hart * 64
        add t1, t1, t2          # t1 = &m_ipi_page.hart[target_hart]
        
        # Acquire lock for this hart (offset 16)
        addi t2, t1, 16         # t2 = &lock
        li t3, 1
1:      amoswap.d.aq t4, t3, (t2)  # Atomic swap with acquire semantics
        bnez t4, 1b             # If was locked (returned 1), retry
        
        # Lock acquired - critical section
        # Increment pending
        ld t3, 8(t1)            # Load pending
        addi t3, t3, 1          # Increment
        sd t3, 8(t1)            # Store back

        fence w, w
        
        # Set MSIP to trigger interrupt
        ld t0, 56(sp)           # Load target hart
        li t4, 0x2000000
        slli t5, t0, 2
        add t4, t4, t5          # t4 = &CLINT_MSIP(target_hart)
        li t5, 1
        sw t5, 0(t4)            # Set MSIP
        
        fence w, w
        
        # Release lock (offset 16)
        sd zero, 16(t1)         # lock = 0
        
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
