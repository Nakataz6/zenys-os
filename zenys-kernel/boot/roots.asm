; Коренните сертификати за HTTPS (от assets/ca-roots.pem, виж tools/make_roots.py)
section .rodata
global ca_roots, ca_roots_end
align 16
ca_roots: incbin "roots.bin"
ca_roots_end:
