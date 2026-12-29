#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Memory for graphics tables; stops the program if there is none. The fast
 * kind is internal RAM if enough of it is free, everything else is PSRAM. */
void *fx_allocate(size_t size, bool fast);
/* Called now and then in long calculations, to let other tasks run. */
void fx_pause(void);
