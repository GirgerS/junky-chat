#include "stdlib.h"
#include "stdio.h"
#include "stdint.h"
#include "string.h"
#include "errno.h"
#include "stdbool.h"
#include "locale.h"
#include "assert.h"

#include "unistd.h"
#include "sys/socket.h"
#include "sys/types.h"
#include "netdb.h"

#include "ncurses.h"
#include "common.h"
#include "client.h"

#define PROMPT_HEIGHT 10


bool ParseSendFileCommand(char *message, int64_t message_len, char **filename, int64_t *filename_len) {	
	const char *send_file = "--file";

	assert(filename && filename_len);

	// trimming
	int64_t trimmed = 0;	
	while (true) {
		if (trimmed >= message_len) return false;
		if (*(message) != ' ') break;
		++trimmed;
		++message;
	}

	int64_t send_file_len = strlen(send_file);
	int64_t remaining_len = message_len - trimmed;	
	if (remaining_len < send_file_len) return false;

	if (strncmp(send_file, message, send_file_len) != 0) return false;	

	int64_t to_skip = send_file_len + 1; // + backspace
	remaining_len -= to_skip;
	message += to_skip;
	if (remaining_len < 1) return false; 
	
	*filename_len = remaining_len;
	*filename = message;
	return true;
}

void DrawBox(int x, int y, int width, int height) {
	int left = x;
	int top = y;
	int bottom = y + height - 1;
	int right = x + width - 1;

	mvhline(top, left, 0, width - 1);
	mvhline(bottom, left, 0, width - 1);
	mvvline(top, left, 0, height);
	mvvline(top, right, 0, height);

	mvaddch(top, left, ACS_ULCORNER);
	mvaddch(top, right, ACS_URCORNER);
	mvaddch(bottom, left, ACS_LLCORNER);
	mvaddch(bottom, right, ACS_LRCORNER);
}

void Cleanup() {
	endwin();
}

WINDOW *CreateWindow(int x, int y, int width, int height) {
	WINDOW *window = newwin(height-2, width-2, y+1, x+1);
	scrollok(window, TRUE);
	nodelay(window, TRUE);

	DrawBox(x, y, width, height);
	wrefresh(window);			

	return window;
}

void RecieveAndDisplayMessages(Server *server, WINDOW *display) {
	static char message[MESSAGE_SIZE];
	int res = recv(server->fd, message, MESSAGE_SIZE, MSG_DONTWAIT);
	
	
	if (res == -1 && (errno == EWOULDBLOCK || errno == EAGAIN)) {
		// got no messages
		return;	
	}

	if (res == 0) {
		Cleanup();
		exit(0);
	}

	MessageType type;
	int32_t payload_len;
	char *payload;
	ReadMessage(message, &type, &payload_len, &payload);

	TextMessage data;
	ParseTextMessagePayload(payload, payload_len, &data);

	wprintw(display, "%.*s: %.*s\n", data.username_len, data.username, data.text_len, data.text);
	wrefresh(display);
}

int main(int argc, char **argv) {	
	setlocale(LC_ALL, "");
	if (argc != 3) {
		if (argc > 3) {
			fprintf(stdout, "ui: too many arguments\n");
		} else {
			fprintf(stdout, "ui: too few argumenets\n");
		}
		fprintf(stdout, "usage: ui <host_address> <port>\n");
		exit(0);
	}	
	
	char *host_address = argv[1];
	char *port = argv[2];

	Server server;
	User me;

	bool ok = Connect(&server, host_address, port);	
	if (!ok) return 0;
	ok = Login(&server, &me);
	if (!ok) return 0;


	WINDOW *main = initscr();
	nodelay(main, TRUE);
	cbreak();
	noecho();	

	int32_t max_x;
	int32_t max_y;
	getmaxyx(main, max_y, max_x);

	int prompt_y = max_y - PROMPT_HEIGHT;
	WINDOW *messages = CreateWindow(0, 0, max_x, prompt_y);
	WINDOW *prompt = CreateWindow(0, prompt_y, max_x, PROMPT_HEIGHT);
	refresh();

	MessageBuffer buffer = {0};
	while (1) {
		RecieveAndDisplayMessages(&server, messages);
 
		int ch = wgetch(prompt);
		if (ch == ERR) goto skip;
		const char DEL = 127;
		if (ch == DEL) {
			int x, y;
			getyx(prompt, y, x);	
			if (x == 0) goto skip;
			wmove(prompt, y, x-1);
			wdelch(prompt);	

			wrefresh(prompt);
		
			// should i make separate function for this? 
			while (true) {	
				if (buffer.cursor == 0) break;	
				buffer.cursor -= 1;

				bool is_continuation = (buffer.mem[buffer.cursor] & 0xC0) == 0x80;
				if (!is_continuation) break;
			}

			goto skip;
		}
		if (ch == '\n') {		
			char *filename;
			int64_t filename_len;
			bool is_command = ParseSendFileCommand(buffer.mem, buffer.cursor, &filename, &filename_len);
		
			if (is_command) {
				wprintw(messages, "Client: Got send file command, trying to send %.*s\n", (int)filename_len, filename);
				bool ok = SendFile(&server, me, messages, filename, filename_len);
				if (!ok) wprintw(messages, "Client: Failed\n");
				else wprintw(messages, "Client: Success\n");

				buffer.cursor = 0;
				wrefresh(messages);
				wclear(prompt);
				goto skip;
				
			}

			bool ok = Send(&server, buffer, me);
			if (!ok) {
				Cleanup();
				exit(0);
			}

			buffer.cursor = 0;
			wrefresh(messages);
			wclear(prompt);
			goto skip;
		}

		if (buffer.cursor >= MESSAGE_SIZE) { 
			goto skip;	
		}

		wprintw(prompt, "%c", ch);
		buffer.mem[buffer.cursor++] = ch;

	skip:
		wrefresh(prompt);
		usleep(16666); // TODO: unhardcode
	}

	Cleanup();
	return 0;
}
