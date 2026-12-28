/* The game library's own part: see game_library.h. */
int _fltused = 0;       /* the linker wants this wherever floating point is used */

__declspec(dllexport) const char mga2_game_version[] = MGA2_GAME_VERSION;

/* Reserve the stack one page at a time, as Windows requires. rax holds the size. */
__attribute__((naked)) void __chkstk(void) {
    __asm__("pushq %rcx\n"
            "pushq %rax\n"
            "cmpq $0x1000, %rax\n"
            "leaq 24(%rsp), %rcx\n"
            "jb 2f\n"
            "1: subq $0x1000, %rcx\n"
            "testb %cl, (%rcx)\n"
            "subq $0x1000, %rax\n"
            "cmpq $0x1000, %rax\n"
            "ja 1b\n"
            "2: subq %rax, %rcx\n"
            "testb %cl, (%rcx)\n"
            "popq %rax\n"
            "popq %rcx\n"
            "retq\n");
}

int __stdcall _DllMainCRTStartup(void *module, unsigned long reason, void *reserved) {
    (void)module; (void)reason; (void)reserved;
    return 1;
}
