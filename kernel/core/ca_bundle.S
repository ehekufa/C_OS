    .section .rodata
    .balign 4
    .global cos_ca_bundle
    .global cos_ca_bundle_end
    .global cos_ca_bundle_size
    .type cos_ca_bundle, @object
cos_ca_bundle:
    .incbin "third_party/ca-certificates/ca-bundle.pem"
    .byte 0
cos_ca_bundle_end:
cos_ca_bundle_size:
    .long cos_ca_bundle_end - cos_ca_bundle - 1
    .size cos_ca_bundle, cos_ca_bundle_end - cos_ca_bundle

    .section .note.GNU-stack,"",@progbits
