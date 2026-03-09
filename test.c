#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <limits.h>

void find_c_files(const char *base_path) {
    char path[PATH_MAX];
    struct dirent *entry;
    struct stat statbuf;
    DIR *dir = opendir(base_path);
    if (!dir) return;
    while ((entry = readdir(dir)) != NULL)\
    {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        snprintf(path, sizeof(path), "%s/%s", base_path, entry->d_name);
        if (stat(path, &statbuf) == 0)
        {
            if (S_ISDIR(statbuf.st_mode))
                find_c_files(path);
            else
            {
                char *dot = strrchr(entry->d_name, '.');
                if (dot && strcmp(dot, ".c") == 0)
                {
                    int s = 0;
                    int e = 0;
                    int tmp = 0;
                    while (path[tmp])
                    {
                        if (path[tmp] == '/')
                        {
                            e = tmp;
                        }
                        tmp++;
                    }
                    e++;
                    while (path[e])
                        path[s++] = path[e++];
                    path[s] = 0;
                    printf("%s\n", path);
                }
            }
        }
    }
    closedir(dir);
}

int main(int argc, char **argv) {
    const char *start_dir = (argc > 1) ? argv[1] : ".";
    find_c_files(start_dir);
    return 0;
}