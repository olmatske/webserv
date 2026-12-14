NAME		=	webserv

CXX			=	c++

CXXFLAGS	=	-Wall -Wextra -Werror -std=c++17 -Iinc -MMD -MP

SRCS		=	src/main.cpp \
				src/config/Config.cpp \
				src/config/HttpRequest.cpp \
				src/config/LocationConfig.cpp \
				src/config/ServerConfig.cpp \
				

OBJ_DIR		=	obj
OBJS		=	$(SRCS:%.cpp=$(OBJ_DIR)/%.o)
INCS		=	$(OBJS:.o=.d)

all:		$(NAME)

$(NAME):	$(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $(NAME)

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(OBJ_DIR)

fclean: clean
	rm -f $(NAME)

re: fclean all

-include $(INCS)

.PHONY: all clean fclean re
