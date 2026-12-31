// The dot product of dot_product.h on the vector unit (PIE) of the ESP32-P4, 8 samples a round.
//
// The window is put together from the 16-byte blocks it lies in. All addresses are made multiples of 16 here, so the
// unit's setting for misaligned loads (CFG, which FreeRTOS does not save) makes no difference. Only blocks that hold
// samples of the window are read, and of the taps nothing but the taps.
//
// XACC has 40 bits and saturates. 504 products of at most 2^30 stay below 2^39, so its lower 32 bits are the sum as
// 32 bits wrap around.
//
// No hardware loop (esp.lp.setup): on chip revisions before 3.0 its state can get lost at a task switch, no revision
// allows a vector instruction at its end, and a task that uses one pays for it at each switch.

    .section .text.rrc_dot_vector, "ax", @progbits
    .global rrc_dot_vector
    .type   rrc_dot_vector, @function
    .balign 16

// int32_t rrc_dot_vector(const int16_t *taps, const int16_t *window, size_t count)
rrc_dot_vector:
    slli    a2, a2, 1
    add     a3, a1, a2
    addi    a3, a3, -1
    andi    a3, a3, -16                 // The block of the window's last sample
    andi    a4, a1, -16                 // That of the first
    esp.movx.w.sar.bytes a1             // Takes the lower 4 bits: where in it the window starts
    srli    a5, a2, 4
    addi    a5, a5, -1                  // Rounds before the last
    esp.zero.xacc
    esp.vld.128.ip  q0, a4, 16          // Samples
    esp.vld.128.ip  q2, a0, 16          // Taps
    beqz    a5, 2f
1:
    esp.vld.128.ip  q1, a4, 16
    addi    a5, a5, -1
    esp.src.q.qup   q3, q0, q1          // q3 = 8 samples out of q0 and q1, then q0 = q1
    esp.vmulas.s16.xacc.ld.ip q2, a0, 16, q2, q3    // XACC += q2 * q3, then the next taps
    bnez    a5, 1b
2:
    // An aligned window ends with q0. This then loads q0's block again, not the one behind the window
    esp.vld.128.ip  q1, a3, 0
    esp.src.q       q3, q0, q1
    esp.vmulas.s16.xacc q2, q3
    esp.movx.r.xacc.l a0
    ret
    .size   rrc_dot_vector, .-rrc_dot_vector
