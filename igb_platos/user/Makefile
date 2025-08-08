CC ?= gcc
CFLAGS += -O2 -Wall -Wextra

all: platos_igb_user

platos_igb_user: platos_igb_user.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f platos_igb_user