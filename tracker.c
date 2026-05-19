/*
** tracker.c — wrapper implementations.
**
** Includes tracker.h FIRST (so we see the macros it installs), then UNDEFs
** them, so the wrapper bodies below call the real libc functions. The
** wrappers log every alloc/free to a file descriptor chosen by the tester
** (passed via the LT_LOG_FD environment variable).
**
** We also maintain a small set of currently-live addresses. This lets
** lt_free():
**   • detect frees of addresses we never allocated (e.g. uninitialized
**     pointers) and SKIP the real free() call — so the program doesn't
**     crash on the first invalid free, and we can keep logging every
**     subsequent one for the report.
**   • safely call the real free() only when we know the address came from
**     one of our wrappers.
*/

#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>

#include "tracker.h"

#undef malloc
#undef calloc
#undef realloc
#undef strdup
#undef free

/* ── Log fd lookup ────────────────────────────────────────────────────────── */

static int	get_log_fd(void)
{
	static int	fd = -1;
	const char	*env;

	if (fd != -1)
		return (fd);
	env = getenv("LT_LOG_FD");
	if (!env)
		fd = 2;
	else
		fd = atoi(env);
	return (fd);
}

/* ── Live-address set ─────────────────────────────────────────────────────── */
/*
** Simple chained hash table. Bucket count is a power of two so we can mask.
** All allocations for nodes use the real malloc (we undef'd above).
*/

#define LT_BUCKETS 8192

typedef struct s_node
{
	void			*addr;
	struct s_node	*next;
}	t_node;

static t_node	*g_set[LT_BUCKETS];

static unsigned	addr_hash(void *addr)
{
	unsigned long long	v;

	v = (unsigned long long)addr;
	v ^= v >> 17;
	v *= 0x9E3779B1ULL;
	v ^= v >> 13;
	return ((unsigned)(v & (LT_BUCKETS - 1)));
}

static void	set_add(void *addr)
{
	unsigned	h;
	t_node		*n;

	if (!addr)
		return ;
	n = (t_node *)malloc(sizeof(*n));
	if (!n)
		return ;
	n->addr = addr;
	h = addr_hash(addr);
	n->next = g_set[h];
	g_set[h] = n;
}

static int	set_remove(void *addr)
{
	unsigned	h;
	t_node		**link;
	t_node		*tmp;

	if (!addr)
		return (0);
	h = addr_hash(addr);
	link = &g_set[h];
	while (*link)
	{
		if ((*link)->addr == addr)
		{
			tmp = *link;
			*link = tmp->next;
			free(tmp);
			return (1);
		}
		link = &(*link)->next;
	}
	return (0);
}

/* ── Wrappers ─────────────────────────────────────────────────────────────── */

void	*lt_malloc(size_t size, const char *file, int line, const char *func)
{
	void	*ptr;

	ptr = malloc(size);
	dprintf(get_log_fd(), "ALLOC %p %zu %s:%d %s\n",
		ptr, size, file, line, func);
	set_add(ptr);
	return (ptr);
}

void	*lt_calloc(size_t nmemb, size_t size, const char *file, int line, const char *func)
{
	void	*ptr;

	ptr = calloc(nmemb, size);
	dprintf(get_log_fd(), "ALLOC %p %zu %s:%d %s\n",
		ptr, nmemb * size, file, line, func);
	set_add(ptr);
	return (ptr);
}

void	*lt_realloc(void *ptr, size_t size, const char *file, int line, const char *func)
{
	void	*newptr;

	if (ptr)
	{
		dprintf(get_log_fd(), "FREE %p %s:%d %s\n",
			ptr, file, line, func);
		set_remove(ptr);
	}
	newptr = realloc(ptr, size);
	if (newptr)
	{
		dprintf(get_log_fd(), "ALLOC %p %zu %s:%d %s\n",
			newptr, size, file, line, func);
		set_add(newptr);
	}
	return (newptr);
}

char	*lt_strdup(const char *s, const char *file, int line, const char *func)
{
	char	*dup;

	dup = strdup(s);
	if (dup)
	{
		dprintf(get_log_fd(), "ALLOC %p %zu %s:%d %s\n",
			dup, strlen(s) + 1, file, line, func);
		set_add(dup);
	}
	return (dup);
}

/*
** SAFE FREE: always log the call, including free(NULL).
**
** free(NULL) is a legal no-op per the C standard, but it often indicates
** an uninitialized pointer (e.g. `int *p; ... free(p);` where p happened
** to land on a zeroed stack slot). The analyzer reports these as an
** informational note rather than an error.
**
** For non-NULL pointers, we only call the real free() if we actually
** allocated this address. Otherwise we skip — to avoid crashing on garbage
** and so subsequent invalid frees can still be logged and reported.
*/
void	lt_free(void *ptr, const char *file, int line, const char *func)
{
	if (!ptr)
	{
		dprintf(get_log_fd(), "NULLFREE %s:%d %s\n", file, line, func);
		return ;
	}
	dprintf(get_log_fd(), "FREE %p %s:%d %s\n",
		ptr, file, line, func);
	if (set_remove(ptr))
		free(ptr);
}
