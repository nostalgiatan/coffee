# OpenSSL 3, Linux LP64. SSL_ctrl and SSL_CTX_ctrl back the public macros.
c def TLS_client_method() -> object:
c def TLS_server_method() -> object:
c def SSL_CTX_new(method: object) -> object:
c def SSL_CTX_free(ctx: object) -> void:
c def SSL_CTX_ctrl(ctx: object, cmd: int(4)+, arg: int, ptr: object) -> int:
c def SSL_CTX_set_options(ctx: object, options: int(8)-) -> int(8)-:
c def SSL_CTX_clear_options(ctx: object, options: int(8)-) -> int(8)-:
c def SSL_CTX_set_verify(ctx: object, mode: int(4)+, callback: object) -> void:
c def SSL_CTX_set_default_verify_paths(ctx: object) -> int(4)+:
c def SSL_CTX_load_verify_file(ctx: object, path: object) -> int(4)+:
c def SSL_CTX_use_certificate_chain_file(ctx: object, path: object) -> int(4)+:
c def SSL_CTX_set_default_passwd_cb_userdata(ctx: object, data: object) -> void:
c def SSL_CTX_use_PrivateKey_file(ctx: object, path: object, kind: int(4)+) -> int(4)+:
c def SSL_CTX_check_private_key(ctx: object) -> int(4)+:
c def SSL_new(ctx: object) -> object:
c def SSL_free(ssl: object) -> void:
c def SSL_set0_rbio(ssl: object, bio: object) -> void:
c def SSL_set0_wbio(ssl: object, bio: object) -> void:
c def SSL_get_rbio(ssl: object) -> object:
c def SSL_get_wbio(ssl: object) -> object:
c def SSL_ctrl(ssl: object, cmd: int(4)+, arg: int, ptr: object) -> int:
c def SSL_set1_host(ssl: object, host: object) -> int(4)+:
c def SSL_set_hostflags(ssl: object, flags: int(4)-) -> void:
c def SSL_get0_param(ssl: object) -> object:
c def SSL_get0_peer_certificate(ssl: object) -> object:
c def SSL_get_verify_result(ssl: object) -> int:
c def SSL_get_servername(ssl: object, kind: int(4)+) -> object:
c def SSL_connect(ssl: object) -> int(4)+:
c def SSL_accept(ssl: object) -> int(4)+:
c def SSL_read(ssl: object, data: object, size: int(4)+) -> int(4)+:
c def SSL_write(ssl: object, data: object, size: int(4)+) -> int(4)+:
c def SSL_get_error(ssl: object, result: int(4)+) -> int(4)+:
c def SSL_shutdown(ssl: object) -> int(4)+:
