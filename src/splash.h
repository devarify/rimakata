#ifndef RK_SPLASH_H
#define RK_SPLASH_H

/* The logo, as large as the screen, while everything else gets ready. The marks around it light up one after the other. */
#define SPLASH_MARKS 60

void splash_show(void);
/* So many marks shine now. They never go back, and not each step gets a picture of its own: every one waits for the panel. */
void splash_step(int marks);
void splash_end(void);

#endif
