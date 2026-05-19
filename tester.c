#include "lt.h"

/*
** Leak Tester — orchestration
**
** Usage:
**     ./leak-tester <repo_path> [program_args...]
**
** Pipeline:
**   1. Verify the repo path and find its Makefile.
**   2. Create /tmp/lt_repo, copy every .c / .h file there (recursively).
**   3. Prepend `#include "tracker.h"` to every copied .c file.
**   4. Drop tracker.h, tracker.c into the tmp repo.
**   5. Copy the Makefile (or generate a fallback one) and patch it to
**      compile tracker.c too.
**   6. `make` the tmp repo.
**   7. Open the leak log, set LT_LOG_FD to its fd, fork+exec the binary.
**   8. After exit, run the analyzer on the log.
*/

/* ── Path helpers ────────────────────────────────────────────────────────── */

static int	is_c_or_h(const char *name)
{
	const char	*dot;

	dot = strrchr(name, '.');
	if (!dot)
		return (0);
	return (strcmp(dot, ".c") == 0 || strcmp(dot, ".h") == 0);
}

static int	is_makefile(const char *name)
{
	return (strcmp(name, "Makefile") == 0 || strcmp(name, "makefile") == 0);
}

/* ── Recursive directory operations ───────────────────────────────────────── */

static int	make_dir(const char *path)
{
	struct stat	st;

	if (stat(path, &st) == 0 && S_ISDIR(st.st_mode))
		return (0);
	return (mkdir(path, 0755));
}

static int	rmrf(const char *path)
{
	char	cmd[PATH_MAX + 16];

	snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
	return (system(cmd));
}

/* Copy one file, optionally prepending the tracker include + #line. */
static int	copy_file(const char *src, const char *dst, int prepend_include,
				const char *report_name)
{
	int		in;
	int		out;
	char	buf[8192];
	ssize_t	n;

	in = open(src, O_RDONLY);
	if (in < 0)
		return (-1);
	out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (out < 0)
	{
		close(in);
		return (-1);
	}
	if (prepend_include)
	{
		/*
		** Prepend the tracker include, then a #line directive that resets
		** the line counter to 1 and uses the original filename. This means
		** __FILE__ and __LINE__ in the user's code (used by our macros)
		** report the original positions exactly, ignoring the include line.
		*/
		dprintf(out, "#include \"tracker.h\"\n");
		dprintf(out, "#line 1 \"%s\"\n", report_name ? report_name : "user_code");
	}
	while ((n = read(in, buf, sizeof(buf))) > 0)
	{
		if (write(out, buf, n) != n)
		{
			close(in);
			close(out);
			return (-1);
		}
	}
	close(in);
	close(out);
	return (0);
}

/*
** Recursively process the source tree:
**   • .c files → flatten into tmp repo with tracker.h prepended
**   • .h files → flatten into tmp repo as-is
**   • Makefile at the root → return its path for the caller to patch
**   • directories → recurse
**
** "Flatten" because the user's repo may have nested folders; we put
** everything in one directory so the include paths stay simple.
*/
static int	walk_tree(const char *src_dir, const char *dst_dir,
				char *makefile_path, size_t mp_size, int depth)
{
	DIR				*dir;
	struct dirent	*entry;
	char			src[PATH_MAX];
	char			dst[PATH_MAX];
	struct stat		st;
	const char		*name;

	dir = opendir(src_dir);
	if (!dir)
	{
		fprintf(stderr, "leak-tester: cannot open %s: %s\n",
			src_dir, strerror(errno));
		return (-1);
	}
	while ((entry = readdir(dir)) != NULL)
	{
		name = entry->d_name;
		if (name[0] == '.')
			continue ;
		snprintf(src, sizeof(src), "%s/%s", src_dir, name);
		if (stat(src, &st) != 0)
			continue ;
		if (S_ISDIR(st.st_mode))
		{
			walk_tree(src, dst_dir, makefile_path, mp_size, depth + 1);
			continue ;
		}
		if (depth == 0 && is_makefile(name))
		{
			snprintf(makefile_path, mp_size, "%s", src);
			continue ;
		}
		if (is_c_or_h(name))
		{
			snprintf(dst, sizeof(dst), "%s/%s", dst_dir, name);
			if (copy_file(src, dst,
					strcmp(strrchr(name, '.'), ".c") == 0,
					name) != 0)
				fprintf(stderr, "leak-tester: copy failed: %s\n", src);
		}
	}
	closedir(dir);
	return (0);
}

/* ── Tracker file copy ───────────────────────────────────────────────────── */

static int	copy_tracker_files(const char *self_dir)
{
	char	src[PATH_MAX];
	char	dst[PATH_MAX];

	snprintf(src, sizeof(src), "%s/tracker.h", self_dir);
	snprintf(dst, sizeof(dst), "%s/tracker.h", TMP_REPO);
	if (copy_file(src, dst, 0, NULL) != 0)
	{
		fprintf(stderr, "leak-tester: missing tracker.h next to binary\n");
		return (-1);
	}
	snprintf(src, sizeof(src), "%s/tracker.c", self_dir);
	snprintf(dst, sizeof(dst), "%s/tracker.c", TMP_REPO);
	if (copy_file(src, dst, 0, NULL) != 0)
	{
		fprintf(stderr, "leak-tester: missing tracker.c next to binary\n");
		return (-1);
	}
	return (0);
}

/* ── Makefile generation ─────────────────────────────────────────────────── */

/*
** Try to detect the user's NAME from their Makefile so the final binary has
** the expected name. Fallback: "a.out".
*/
static void	detect_binary_name(const char *makefile_path, char *out, size_t out_size)
{
	FILE	*fp;
	char	line[1024];
	char	*eq;
	char	*name;
	char	*end;

	strncpy(out, "a.out", out_size);
	if (!makefile_path[0])
		return ;
	fp = fopen(makefile_path, "r");
	if (!fp)
		return ;
	while (fgets(line, sizeof(line), fp))
	{
		if (strncmp(line, "NAME", 4) != 0)
			continue ;
		eq = strchr(line, '=');
		if (!eq)
			continue ;
		name = eq + 1;
		while (*name == ' ' || *name == '\t')
			name++;
		end = name;
		while (*end && *end != ' ' && *end != '\t' && *end != '\n')
			end++;
		*end = 0;
		if (*name)
			snprintf(out, out_size, "%s", name);
		break ;
	}
	fclose(fp);
}

/*
** Generate a Makefile that picks up every .c in /tmp/lt_repo and builds the
** binary with the user's expected name. We don't try to honor the user's
** Makefile exactly — too many variants — but the binary name is preserved.
*/
static int	write_makefile(const char *binary_name)
{
	char	path[PATH_MAX];
	FILE	*fp;

	snprintf(path, sizeof(path), "%s/Makefile", TMP_REPO);
	fp = fopen(path, "w");
	if (!fp)
		return (-1);
	fprintf(fp,
		"NAME = %s\n"
		"CC = cc\n"
		"CFLAGS = -w\n"
		"SRC = $(wildcard *.c)\n"
		"OBJ = $(SRC:.c=.o)\n"
		"\n"
		"all: $(NAME)\n"
		"\n"
		"$(NAME): $(OBJ)\n"
		"\t$(CC) $(CFLAGS) $(OBJ) -o $(NAME)\n"
		"\n"
		"%%.o: %%.c\n"
		"\t$(CC) $(CFLAGS) -c $< -o $@\n"
		"\n"
		"clean:\n"
		"\trm -f $(OBJ)\n"
		"\n"
		"fclean: clean\n"
		"\trm -f $(NAME)\n"
		"\n"
		"re: fclean all\n",
		binary_name);
	fclose(fp);
	return (0);
}

/* ── Build & run ─────────────────────────────────────────────────────────── */

static int	build_tmp_repo(void)
{
	char	cmd[PATH_MAX + 64];
	int		rc;

	snprintf(cmd, sizeof(cmd), "cd '%s' && make 2>&1", TMP_REPO);
	printf("\033[1;36m[leak-tester]\033[0m building...\n");
	rc = system(cmd);
	if (rc != 0)
	{
		fprintf(stderr, "\033[1;31m[leak-tester]\033[0m build failed (exit %d)\n", rc);
		return (-1);
	}
	return (0);
}

static int	run_binary(const char *binary_name, char *const user_args[])
{
	char	binpath[PATH_MAX];
	int		log_fd;
	pid_t	pid;
	int		status;
	char	fd_str[16];

	snprintf(binpath, sizeof(binpath), "%s/%s", TMP_REPO, binary_name);

	log_fd = open(TMP_LOG, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (log_fd < 0)
	{
		fprintf(stderr, "leak-tester: cannot open log\n");
		return (-1);
	}

	printf("\033[1;36m[leak-tester]\033[0m running: %s", binpath);
	for (int i = 0; user_args[i]; i++)
		printf(" %s", user_args[i]);
	printf("\n");
	printf("\033[1;36m[leak-tester]\033[0m ── program output ──\n");
	fflush(stdout);

	pid = fork();
	if (pid < 0)
	{
		close(log_fd);
		return (-1);
	}
	if (pid == 0)
	{
		snprintf(fd_str, sizeof(fd_str), "%d", log_fd);
		setenv("LT_LOG_FD", fd_str, 1);
		/* Build argv: binary first, then user args */
		int	argc = 0;
		while (user_args[argc])
			argc++;
		char	**argv = calloc(argc + 2, sizeof(char *));
		argv[0] = (char *)binpath;
		for (int i = 0; i < argc; i++)
			argv[i + 1] = user_args[i];
		argv[argc + 1] = NULL;
		execv(binpath, argv);
		fprintf(stderr, "leak-tester: execv failed: %s\n", strerror(errno));
		_exit(127);
	}
	waitpid(pid, &status, 0);
	close(log_fd);
	printf("\033[1;36m[leak-tester]\033[0m ── program done ──\n");
	return (0);
}

/* ── Self-locator: find directory of the running binary ───────────────────── */

static void	find_self_dir(const char *argv0, char *out, size_t out_size)
{
	char	link[PATH_MAX];
	ssize_t	n;
	char	*slash;

	n = readlink("/proc/self/exe", link, sizeof(link) - 1);
	if (n > 0)
	{
		link[n] = 0;
		slash = strrchr(link, '/');
		if (slash)
		{
			*slash = 0;
			snprintf(out, out_size, "%s", link);
			return ;
		}
	}
	/* Fallback for non-Linux: use argv[0] */
	snprintf(out, out_size, "%s", argv0);
	slash = strrchr(out, '/');
	if (slash)
		*slash = 0;
	else
		snprintf(out, out_size, ".");
}

/* ── Main ─────────────────────────────────────────────────────────────────── */

static void	usage(const char *prog)
{
	fprintf(stderr,
		"Usage: %s <repo_path> [program args...]\n"
		"\n"
		"  repo_path     Path to the C project to test.\n"
		"  program args  Arguments to pass to the user's program.\n"
		"\n"
		"Example: %s ~/projects/push_swap 3 1 4 1 5 9\n",
		prog, prog);
}

int	main(int argc, char **argv)
{
	char	self_dir[PATH_MAX];
	char	makefile_path[PATH_MAX] = "";
	char	binary_name[256];
	char	*no_args[] = { NULL };
	char	**user_args;

	if (argc < 2)
	{
		usage(argv[0]);
		return (1);
	}

	find_self_dir(argv[0], self_dir, sizeof(self_dir));

	printf("\033[1;36m[leak-tester]\033[0m source repo: %s\n", argv[1]);
	printf("\033[1;36m[leak-tester]\033[0m tmp repo:    %s\n", TMP_REPO);

	/* Clean tmp repo */
	rmrf(TMP_REPO);
	if (make_dir(TMP_REPO) != 0)
	{
		fprintf(stderr, "leak-tester: cannot create %s\n", TMP_REPO);
		return (1);
	}

	/* Copy source */
	printf("\033[1;36m[leak-tester]\033[0m copying source files...\n");
	if (walk_tree(argv[1], TMP_REPO, makefile_path,
			sizeof(makefile_path), 0) != 0)
		return (1);

	/* Drop tracker files */
	if (copy_tracker_files(self_dir) != 0)
		return (1);

	/* Detect binary name from user's Makefile, then write our own */
	detect_binary_name(makefile_path, binary_name, sizeof(binary_name));
	printf("\033[1;36m[leak-tester]\033[0m binary name: %s\n", binary_name);
	if (write_makefile(binary_name) != 0)
		return (1);

	/* Build */
	if (build_tmp_repo() != 0)
		return (1);

	/* Run */
	if (argc > 2)
		user_args = &argv[2];
	else
		user_args = no_args;
	if (run_binary(binary_name, user_args) != 0)
		return (1);

	/* Analyze */
	analyze(TMP_LOG);

	return (0);
}
