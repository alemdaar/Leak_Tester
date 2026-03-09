#include <stdlib.h>
#include <stdio.h>

void function_test(int size)
{
    char *buffer = malloc(size);
    if (!buffer)
        return;
    free(buffer);
}

int main()
{
    printf("--- Starting Tester ---\n");

    // Test 1: Simple malloc
    char *str = malloc(15);
    
    // Test 2: Malloc with sizeof
    int *array = malloc(sizeof(int) * 10);

    if (str)
    {
        // Test 3: Indented free
        free(str);
    }

    // Test 4: Malloc inside a loop
    for (int i = 0; i < 3; i++)
    {
        void *tmp = malloc(64);
        free(tmp);
    }

    function_test(42);

    free(array);
    return (0);
}