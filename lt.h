#ifndef LT_H
# define LT_H

# include <stdio.h>
# include <stdlib.h>
# include <string.h>
# include <unistd.h>
# include <fcntl.h>
# include <dirent.h>
# include <sys/stat.h>
# include <sys/wait.h>
# include <limits.h>
# include <errno.h>

# define TMP_REPO "/tmp/lt_repo"
# define TMP_LOG  "/tmp/lt_log.txt"

void	analyze(const char *log_path);

#endif
