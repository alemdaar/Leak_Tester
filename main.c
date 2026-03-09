#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <stdio.h>
#include "get_next_line/get_next_line_bonus.h"
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
#include <limits.h>


typedef struct info {
    const char  *folder_name;
    int         files_cout;
    int         copy_std0;
    int         copy_std1;
    int         copy_std2;
} info;

info dainfo;

void copy_stds()
{
    dup2(dainfo.copy_std0, 0);
    dup2(dainfo.copy_std1, 1);
    dup2(dainfo.copy_std2, 2);
}
void restore_stds()
{
    dup2(0, dainfo.copy_std0);
    dup2(1, dainfo.copy_std1);
    dup2(2, dainfo.copy_std2);
}

void close_copy_fds()
{
    close(dainfo.copy_std0);
    close(dainfo.copy_std1);
    close(dainfo.copy_std2);
    return ;
}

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

int count_files()
{
    int fd = open("tmp", O_RDWR | O_CREAT, 0644);
    if (fd == -1)
    {
        dprintf (2, "failed to open a file !\n");
        exit(12);
    }
    pid_t pid = fork();
    if (pid == -1)
    {
        dprintf (2, "fork failed !\n");
        exit(13);
    }
    if (pid == 0)
    {
        dup2(fd, 1);
        close(fd);
        find_c_files(dainfo.folder_name);
        exit(0);
    }
    else
    {
        wait(NULL);
    }
    int fd2 = open("tmp2", O_WRONLY | O_CREAT, 0644);
    if (fd2 == -1)
    {
        dprintf (2, "failed to open a file !\n");
        exit(12);
    }
    pid = fork();
    if (pid == -1)
    {
        dprintf (2, "fork failed !\n");
        exit(13);
    }
    if (pid == 0)
    {
        dup2(fd, 0);
        dup2(fd2, 1);
        close(fd);
        close(fd2);
        system("wc -l");
        exit(0);
    }
    else
    {
        wait(NULL);
        char *buffer = get_next_line(fd2); // allocted this
        dprintf (2, "number in tmp2 : %d\n", atoi(buffer));
        close(fd);
        close(fd2);
        dainfo.files_cout = atoi(buffer);
        system("rm tmp2");
    }
    return 0;
}

void add_parsing_stuff()
{
    count_files();
    dprintf (2, ".........\n");
    dprintf (2, "lets see the files number !\n");
    dprintf (2, "its : %d\n", dainfo.files_cout);
    // int loop = 0;
    // int fd = open("tmp2", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    // if (fd == -1)
    // {
    //     dprintf (2, "failed to open a file !\n");
    //     exit (12);
    // }
    // while (loop < dainfo.files_cout)
    // {
        
    //     loop++;
    // }
}

int main(int ac, char **av)
{
    if (ac != 2)
    {
        dprintf (2, "ERROR: try again but this time run the program's name then repository's name that you wanna test, like this :\n./a.out <repo's name>\n");\
        dprintf (2, "click something to try again !\n");
        return 1;
    }
    copy_stds();
    dainfo.folder_name = av[1];
    add_parsing_stuff();
    int fd = open("file", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd == -1)
    {
        dprintf (2, "failed to open a file !\n");
        exit(12);
    }
    pid_t pid = fork();
    if (pid == -1)
    {
        dprintf (2, "fork failed !\n");
        exit(13);
    }
    if (pid == 0)
    {
        dup2(fd, 1);
        close(fd);
        char *args[] = {"./push_swap", "1", "3", "2", NULL};
        execve(args[0], args, NULL);
    }
    else
    {
        close(fd);
        wait(NULL);
        printf("Tester: push_swap finished and output saved to 'file'\n");
    }
    close_copy_fds();
    return 0;
}