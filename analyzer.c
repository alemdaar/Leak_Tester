#include "lt.h"

/*
** analyzer.c — reads the log file produced by tracker.c and reports
**
**   • Memory leaks: ALLOC entries with no matching FREE.
**   • Double frees: FREE called on an address that's already been freed.
**   • Invalid frees: FREE called on an address that was never allocated.
**
** Uses a simple open-addressed hash table keyed on the address.
*/

#define TABLE_SIZE 65536

typedef struct s_entry
{
	void			*addr;
	size_t			size;
	char			file[256];
	int				line;
	char			func[128];
	int				freed;
	struct s_entry	*next;
}	t_entry;

static t_entry	*g_table[TABLE_SIZE];
static t_entry	*g_double_frees;
static t_entry	*g_invalid_frees;
static t_entry	*g_null_frees;

static unsigned	hash_addr(void *addr)
{
	unsigned long long	v;

	v = (unsigned long long)addr;
	v ^= v >> 17;
	v *= 0x9E3779B1;
	v ^= v >> 13;
	return ((unsigned)(v & (TABLE_SIZE - 1)));
}

static t_entry	*find_entry(void *addr)
{
	unsigned	h;
	t_entry		*e;

	h = hash_addr(addr);
	e = g_table[h];
	while (e)
	{
		if (e->addr == addr)
			return (e);
		e = e->next;
	}
	return (NULL);
}

static void	add_alloc(void *addr, size_t size, const char *file, int line, const char *func)
{
	unsigned	h;
	t_entry		*e;

	if (!addr)
		return ;
	e = find_entry(addr);
	if (e && !e->freed)
	{
		/* shouldn't normally happen — treat as overwrite */
		strncpy(e->file, file, sizeof(e->file) - 1);
		e->file[sizeof(e->file) - 1] = 0;
		strncpy(e->func, func, sizeof(e->func) - 1);
		e->func[sizeof(e->func) - 1] = 0;
		e->line = line;
		e->size = size;
		return ;
	}
	if (e && e->freed)
	{
		/* address was reused after free — reset it */
		e->freed = 0;
		e->size = size;
		e->line = line;
		strncpy(e->file, file, sizeof(e->file) - 1);
		e->file[sizeof(e->file) - 1] = 0;
		strncpy(e->func, func, sizeof(e->func) - 1);
		e->func[sizeof(e->func) - 1] = 0;
		return ;
	}
	e = calloc(1, sizeof(*e));
	if (!e)
		return ;
	e->addr = addr;
	e->size = size;
	e->line = line;
	strncpy(e->file, file, sizeof(e->file) - 1);
	strncpy(e->func, func, sizeof(e->func) - 1);
	h = hash_addr(addr);
	e->next = g_table[h];
	g_table[h] = e;
}

static void	add_to_list(t_entry **list, void *addr, const char *file, int line, const char *func)
{
	t_entry	*e;

	e = calloc(1, sizeof(*e));
	if (!e)
		return ;
	e->addr = addr;
	e->line = line;
	strncpy(e->file, file, sizeof(e->file) - 1);
	strncpy(e->func, func, sizeof(e->func) - 1);
	e->next = *list;
	*list = e;
}

static void	process_free(void *addr, const char *file, int line, const char *func)
{
	t_entry	*e;

	if (!addr)
		return ; /* free(NULL) is legal and a no-op */
	e = find_entry(addr);
	if (!e)
	{
		add_to_list(&g_invalid_frees, addr, file, line, func);
		return ;
	}
	if (e->freed)
	{
		add_to_list(&g_double_frees, addr, file, line, func);
		return ;
	}
	e->freed = 1;
}

static void	parse_line(char *line)
{
	char	type[16];
	void	*addr;
	size_t	size;
	char	loc[384];
	char	file[256];
	int	lineno;
	char	func[128];
	char	*colon;
	int	n;

	/* Read the type token first — it determines what fields follow. */
	if (sscanf(line, "%15s", type) < 1)
		return ;
	if (strcmp(type, "ALLOC") == 0)
	{
		n = sscanf(line, "%*s %p %zu %383s %127s", &addr, &size, loc, func);
		if (n < 4)
			return ;
		colon = strrchr(loc, ':');
		if (!colon)
			return ;
		*colon = 0;
		strncpy(file, loc, sizeof(file) - 1);
		file[sizeof(file) - 1] = 0;
		lineno = atoi(colon + 1);
		add_alloc(addr, size, file, lineno, func);
	}
	else if (strcmp(type, "FREE") == 0)
	{
		n = sscanf(line, "%*s %p %383s %127s", &addr, loc, func);
		if (n < 3)
			return ;
		colon = strrchr(loc, ':');
		if (!colon)
			return ;
		*colon = 0;
		strncpy(file, loc, sizeof(file) - 1);
		file[sizeof(file) - 1] = 0;
		lineno = atoi(colon + 1);
		process_free(addr, file, lineno, func);
	}
	else if (strcmp(type, "NULLFREE") == 0)
	{
		n = sscanf(line, "%*s %383s %127s", loc, func);
		if (n < 2)
			return ;
		colon = strrchr(loc, ':');
		if (!colon)
			return ;
		*colon = 0;
		strncpy(file, loc, sizeof(file) - 1);
		file[sizeof(file) - 1] = 0;
		lineno = atoi(colon + 1);
		add_to_list(&g_null_frees, NULL, file, lineno, func);
	}
}

static int	count_list(t_entry *list)
{
	int	n;

	n = 0;
	while (list)
	{
		n++;
		list = list->next;
	}
	return (n);
}

static int	count_leaks(void)
{
	int		i;
	int		n;
	t_entry	*e;

	n = 0;
	i = 0;
	while (i < TABLE_SIZE)
	{
		e = g_table[i];
		while (e)
		{
			if (!e->freed)
				n++;
			e = e->next;
		}
		i++;
	}
	return (n);
}

static size_t	total_leaked_bytes(void)
{
	int		i;
	size_t	total;
	t_entry	*e;

	total = 0;
	i = 0;
	while (i < TABLE_SIZE)
	{
		e = g_table[i];
		while (e)
		{
			if (!e->freed)
				total += e->size;
			e = e->next;
		}
		i++;
	}
	return (total);
}

void	analyze(const char *log_path)
{
	FILE	*fp;
	char	line[1024];
	int		leaks;
	int		dfrees;
	int		ifrees;
	int		nfrees;
	int		i;
	t_entry	*e;

	fp = fopen(log_path, "r");
	if (!fp)
	{
		fprintf(stderr, "leak-tester: cannot open log: %s\n", log_path);
		return ;
	}
	while (fgets(line, sizeof(line), fp))
		parse_line(line);
	fclose(fp);

	leaks = count_leaks();
	dfrees = count_list(g_double_frees);
	ifrees = count_list(g_invalid_frees);
	nfrees = count_list(g_null_frees);

	printf("\n");
	printf("\033[1m========== LEAK TESTER REPORT ==========\033[0m\n\n");

	if (leaks == 0 && dfrees == 0 && ifrees == 0 && nfrees == 0)
	{
		printf("\033[1;32m✓ All clean — no leaks, double frees, or invalid frees.\033[0m\n\n");
		return ;
	}

	if (leaks > 0)
	{
		printf("\033[1;31m✗ %d unfreed allocation(s) — %zu byte(s) leaked:\033[0m\n",
			leaks, total_leaked_bytes());
		i = 0;
		while (i < TABLE_SIZE)
		{
			e = g_table[i];
			while (e)
			{
				if (!e->freed)
					printf("   %p  (%zu bytes)  allocated at %s:%d  in %s()\n",
						e->addr, e->size, e->file, e->line, e->func);
				e = e->next;
			}
			i++;
		}
		printf("\n");
	}

	if (dfrees > 0)
	{
		printf("\033[1;31m✗ %d double-free(s):\033[0m\n", dfrees);
		e = g_double_frees;
		while (e)
		{
			printf("   %p  freed again at %s:%d  in %s()\n",
				e->addr, e->file, e->line, e->func);
			e = e->next;
		}
		printf("\n");
	}

	if (ifrees > 0)
	{
		printf("\033[1;31m✗ %d invalid free(s) (address never allocated):\033[0m\n", ifrees);
		e = g_invalid_frees;
		while (e)
		{
			printf("   %p  freed at %s:%d  in %s()\n",
				e->addr, e->file, e->line, e->func);
			e = e->next;
		}
		printf("\n");
	}

	if (nfrees > 0)
	{
		printf("\033[1;33m⚠ %d free(NULL) call(s) (legal but often uninitialized pointers):\033[0m\n", nfrees);
		e = g_null_frees;
		while (e)
		{
			printf("   free(NULL) at %s:%d  in %s()\n",
				e->file, e->line, e->func);
			e = e->next;
		}
		printf("\n");
	}

	printf("\033[1m========================================\033[0m\n\n");
}
