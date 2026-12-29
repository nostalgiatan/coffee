# Mark the options as variadic so Apple Silicon receives them on the stack.
c def curl_easy_init() -> object:
c def curl_easy_cleanup(handle: object) -> void:
c def curl_easy_reset(handle: object) -> void:
c def curl_easy_setopt(handle: object, option: int(4)+, args: object) -> int(4)+:
c def curl_easy_getinfo(handle: object, info: int(4)+, args: object) -> int(4)+:
c def curl_easy_perform(handle: object) -> int(4)+:
