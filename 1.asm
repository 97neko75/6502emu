        .segment "VECTORS"
        .word NMI_Handler
        .word START
        .word IRQ_Handler

        .segment "CODE"
START:
        LDA #$05
        TAX
        TAY
        CLC
        ADC #$F0
        ADC #$10
        SEC
        SBC #$0A
        LDA #$FF
        AND #$00
        BEQ EQUAL_LABEL
        JMP ERROR_HALT
EQUAL_LABEL:
        LDA #$01
        AND #$00
        BNE NOT_EQUAL_LABEL
        JMP SUCCESS_HALT
NOT_EQUAL_LABEL:
        JMP ERROR_HALT
SUCCESS_HALT:
        NOP
        JMP SUCCESS_HALT
ERROR_HALT:
        NOP
        JMP ERROR_HALT

NMI_Handler:
        RTI
IRQ_Handler:
        RTI