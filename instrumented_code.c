int main() {
    char *ptr = malloc(10);
    free(ptr);
    printf("FREED ptr - Address : %p\n", ptr);
    int *numbers = malloc(sizeof(int) * 5);
    free(numbers);
    printf("FREED numbers - Address : %p\n", numbers);
    return 0;
    printf("ALLOCATED int *numbers - Address : %p\n", int *numbers);
}
