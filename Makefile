NAME    = leak-tester
CC      = cc
CFLAGS  = -Wall -Wextra -Werror
SRC     = tester.c analyzer.c
OBJ     = $(SRC:.c=.o)
RM      = rm -f

all: $(NAME)

$(NAME): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $(NAME)

%.o: %.c lt.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	$(RM) $(OBJ)

fclean: clean
	$(RM) $(NAME)

re: fclean all

.PHONY: all clean fclean re
