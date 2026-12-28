"""How the game's code is compiled. Part of the version, unlike the rest of build_game.py."""

IMPORTED_DATA = (
    "g_mem", "g_scratchpad", "g_sr_gpu_vram_read_watch", "g_sr_gpu_vram_write_watch",
    "sr_sched_on", "sr_timeslice",
)
COMPILE_FLAGS = (
    "--target=x86_64-pc-windows-msvc", "-c", "-O2", "-DNDEBUG",
    "-DSR_ENABLE_INSTRUCTION_TRACE=0", "-ffp-model=precise", "-ffp-contract=off",
    "-fno-strict-aliasing", "-fno-math-errno", "-nostdlibinc", "-w",
)
