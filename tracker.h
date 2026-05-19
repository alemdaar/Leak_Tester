#ifndef LT_TRACKER_H
# define LT_TRACKER_H

/*
** Pull in the real libc declarations FIRST. If we install our macros before
** the system headers are seen, the macros will eat the prototypes themselves
** (e.g. `void *malloc(size_t)` becomes `void *lt_malloc(...)(size_t)`).
*/
# include <stddef.h>
# include <stdlib.h>
# include <string.h>

void	*lt_malloc(size_t size, const char *file, int line, const char *func);
void	*lt_calloc(size_t nmemb, size_t size, const char *file, int line, const char *func);
void	*lt_realloc(void *ptr, size_t size, const char *file, int line, const char *func);
char	*lt_strdup(const char *s, const char *file, int line, const char *func);
void	lt_free(void *ptr, const char *file, int line, const char *func);

/*
** Macro interception — the preprocessor substitutes every malloc/free/etc.
** call in the user's code with our tracking wrappers. The wrappers receive
** file/line/function info "for free" via __FILE__, __LINE__, __func__.
*/
# define malloc(size)         lt_malloc((size), __FILE__, __LINE__, __func__)
# define calloc(nmemb, size)  lt_calloc((nmemb), (size), __FILE__, __LINE__, __func__)
# define realloc(ptr, size)   lt_realloc((ptr), (size), __FILE__, __LINE__, __func__)
# define strdup(s)            lt_strdup((s), __FILE__, __LINE__, __func__)
# define free(ptr)            lt_free((ptr), __FILE__, __LINE__, __func__)

#endif
