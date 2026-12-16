# Email draft to WCH

Not sent. Attach `WCH-V5F-report.md`.

**Subject:** CH32H417 V5F: random resets with next-branch prediction on (CSR 0xBC0 bit 15)

Hello,

We are using the CH32H417QEU6 and see random resets on the V5F core. We think they are linked to next-branch prediction, which your startup file `startup_ch32h417_v5f.S` turns on by writing 0x1237B3E0 to CSR 0xBC0.

With bit 15 (`nlp_en`) on, 40 of 41 test runs reset within seconds. With only that bit off, 0 of 57 runs did. At the trap, a base register holds a random value, although no instruction has written to it since the code last used it correctly.

We have tested one chip, and so far it only happens with our full firmware, not in a small test program. The attached report has the code, all the test results and what we ruled out.

Could you help us with these questions?

1. Is this a known problem on the V5F?
2. Is it safe to run a product with bit 15 off, writing 0x123733E0?
3. What do the reserved bits 13 and 12 do? Your startup file sets them, but they read back as 0.
4. We also saw the V5F stop completely when interrupts were turned back on while a `divu` was still running (39 of 40 runs). Is that known? Turning bit 15 off did not cure it.
5. At 400 MHz, the startup file's FPU clock dividers give clocks above the limits in the reference manual (V1.7). Which values should we use?

We can run more tests and send the raw logs if that helps.

Best regards,
[Name]
