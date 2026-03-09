NAME = program

CC = cc
CFLAGS = -Wall -Wextra -Werror

SRC = main.c get_next_line/get_next_line_bonus.c get_next_line/get_next_line_utils_bonus.c
OBJ = $(SRC:.c=.o)

all: $(NAME)

$(NAME): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) -o $(NAME)

clean:
	rm -f $(OBJ)

fclean: clean
	rm -f $(NAME)

re: fclean all