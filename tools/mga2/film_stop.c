/* Leaving a film could stop the game for good. The thread that shows the pictures looks whether it has
 * to end, sleeps for a picture's time when there is none, and then waits for the next one without
 * looking again. Told to end during that sleep, it waited for a picture nobody would make, and the
 * game waited for the thread. So the sign to end is set first, and the wait for a picture is let go. */
#include "menu_pointer.h"
#include "recomp.h"

#define FILM_FLAGS 0x8cu
#define FILM_PICTURE_READY 0x98u    /* the semaphore that thread waits for */
#define FILM_THREAD 0x04000000u     /* the thread was made */
#define FILM_ENDED 0x02000000u      /* and has ended */
#define FILM_END 0x08000000u        /* and has to end */
#define SIGNAL_SEMA 0x3f53e640u

void f_089b05f4_game(CpuState *s);
/* The game's routine that ends the thread and clears its pictures away: the film's pictures. */
void f_089b05f4(CpuState *s) {
    uint32_t film = s->r[4], second = s->r[5], flags = mga2_menu_read(film + FILM_FLAGS);
    if ((flags & (FILM_THREAD | FILM_ENDED)) == FILM_THREAD) {
        mga2_menu_write(film + FILM_FLAGS, flags | FILM_END);   /* as the game does itself */
        s->r[4] = mga2_menu_read(film + FILM_PICTURE_READY);
        s->r[5] = 1;
        sr_syscall_lib(s, "ThreadManForUser", SIGNAL_SEMA);
        s->r[4] = film;
        s->r[5] = second;
    }
    f_089b05f4_game(s);
}
