// SPDX-License-Identifier: GPL-2.0-only
/*
 * basic: a deliberately small Commodore-style BASIC workbench.
 *
 * This is an interpreter, not a compiler. Programs are line-numbered,
 * integer-only, and can be saved in HIXFS for later execution.
 */
#include "../sdk/hix.h"

#define BASIC_LINES 64
#define BASIC_TEXT  96
#define BASIC_INPUT 256
#define BASIC_FILE  8192

struct basic_line {
	int number;
	char text[BASIC_TEXT];
};

static struct basic_line program[BASIC_LINES];
static int variables[26];
static char input[BASIC_INPUT];

static int is_space(char c)
{
	return c == ' ' || c == '\t';
}

static int is_digit(char c)
{
	return c >= '0' && c <= '9';
}

static int is_alpha(char c)
{
	return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static char upper(char c)
{
	return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

static void trim(char *s)
{
	int n = (int)hx_strlen(s);

	while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' ||
			 is_space(s[n - 1])))
		s[--n] = '\0';
}

static char *skip_space(char *p)
{
	while (is_space(*p))
		p++;
	return p;
}

static void stop_quote(char *p)
{
	char *end = p;

	while (*end && *end != '"')
		end++;
	*end = '\0';
}

static int word_is(const char *p, const char *word)
{
	while (*word) {
		if (upper(*p++) != *word++)
			return 0;
	}
	return !is_alpha(*p);
}

static int parse_int(char **pp, int *out)
{
	char *p = skip_space(*pp);
	int sign = 1, value = 0;

	if (*p == '-') {
		sign = -1;
		p++;
	}
	if (!is_digit(*p))
		return 0;
	while (is_digit(*p)) {
		value = value * 10 + (*p++ - '0');
		if (value > 32767)
			value = 32767;
	}
	*out = sign * value;
	*pp = p;
	return 1;
}

static int variable_index(char c)
{
	c = upper(c);
	return c >= 'A' && c <= 'Z' ? c - 'A' : -1;
}

static int find_line(int number)
{
	int i;

	for (i = 0; i < BASIC_LINES && program[i].text[0]; i++)
		if (program[i].number == number)
			return i;
	return -1;
}

static void store_line(int number, const char *text)
{
	int i, at = -1;

	for (i = 0; i < BASIC_LINES; i++) {
		if (!program[i].text[0] && at < 0)
			at = i;
		if (program[i].text[0] && program[i].number == number) {
			at = i;
			break;
		}
	}
	if (at < 0)
		return;
	if (!text[0]) {
		program[at].text[0] = '\0';
		return;
	}
	program[at].number = number;
	hx_size n = hx_strlen(text);
	if (n >= BASIC_TEXT)
		n = BASIC_TEXT - 1;
	memcpy(program[at].text, text, n);
	program[at].text[n] = '\0';

	for (i = 0; i < BASIC_LINES; i++) {
		int j;
		for (j = i + 1; j < BASIC_LINES; j++) {
			if (program[j].text[0] &&
			    (!program[i].text[0] ||
			     program[j].number < program[i].number)) {
				struct basic_line tmp = program[i];
				program[i] = program[j];
				program[j] = tmp;
			}
		}
	}
}

static int expression(char **pp, int *ok);

static int factor(char **pp, int *ok)
{
	char *p = skip_space(*pp);
	int value, index;

	if (*p == '(') {
		p++;
		value = expression(&p, ok);
		p = skip_space(p);
		if (*p == ')')
			p++;
		else
			*ok = 0;
		*pp = p;
		return value;
	}
	if (parse_int(&p, &value)) {
		*pp = p;
		return value;
	}
	if (is_alpha(*p)) {
		index = variable_index(*p++);
		*pp = p;
		return variables[index];
	}
	*ok = 0;
	return 0;
}

static int term(char **pp, int *ok)
{
	int value = factor(pp, ok);
	char *p = *pp;

	while (*ok) {
		int rhs;
		char *rhs_p;
		p = skip_space(p);
		if (*p != '*' && *p != '/')
			break;
		rhs_p = p + 1;
		rhs = factor(&rhs_p, ok);
		if (*p == '*')
			value *= rhs;
		else if (rhs)
			value /= rhs;
		else
			*ok = 0;
		p = skip_space(rhs_p);
		*pp = p;
	}
	return value;
}

static int expression(char **pp, int *ok)
{
	int value = term(pp, ok);
	char *p = *pp;

	while (*ok) {
		int rhs;
		char op;
		p = skip_space(p);
		if (*p != '+' && *p != '-')
			break;
		op = *p;
		p++;
		rhs = term(&p, ok);
		value += op == '+' ? rhs : -rhs;
	}
	*pp = p;
	return value;
}

static void list_program(void)
{
	int i;

	for (i = 0; i < BASIC_LINES && program[i].text[0]; i++)
		hx_printf("%d %s\n", program[i].number, program[i].text);
}

static int read_line(const char *prompt)
{
	long n;

	hx_write(1, prompt, (hx_size)hx_strlen(prompt));
	n = hx_read(0, input, sizeof(input) - 1);
	if (n <= 0)
		return 0;
	input[n] = '\0';
	trim(input);
	return 1;
}

static int print_value(char **pp)
{
	int ok = 1, value = expression(pp, &ok);

	if (!ok)
		return 0;
	hx_printf("%d", value);
	return 1;
}

static int execute_line(char *line, int *jump)
{
	char *p = skip_space(line);
	int ok, value, index;

	*jump = -1;
	if (word_is(p, "PRINT")) {
		p += 5;
		p = skip_space(p);
		if (*p == '"') {
			p++;
			while (*p && *p != '"')
				hx_write(1, p++, 1);
		} else if (!print_value(&p)) {
			return 0;
		}
		hx_write(1, "\n", 1);
		return 1;
	}
	if (word_is(p, "LET"))
		p = skip_space(p + 3);
	if (is_alpha(*p) && p[1] == '=') {
		index = variable_index(*p);
		p = skip_space(p + 2);
		ok = 1;
		value = expression(&p, &ok);
		if (!ok)
			return 0;
		variables[index] = value;
		return 1;
	}
	if (word_is(p, "GOTO")) {
		p += 4;
		return parse_int(&p, jump);
	}
	if (word_is(p, "IF")) {
		int target;
		p += 2;
		ok = 1;
		value = expression(&p, &ok);
		p = skip_space(p);
		if (!ok || !word_is(p, "THEN"))
			return 0;
		p += 4;
		if (!parse_int(&p, &target))
			return 0;
		if (value)
			*jump = target;
		return 1;
	}
	if (word_is(p, "END") || word_is(p, "STOP"))
		return 2;
	return 0;
}

static int run_program(void)
{
	int pc = 0, steps = 0;

	while (pc < BASIC_LINES && program[pc].text[0]) {
		int jump, result = execute_line(program[pc].text, &jump);

		if (!result) {
			hx_printf("? ERROR IN %d\n", program[pc].number);
			return 1;
		}
		if (result == 2)
			return 0;
		if (++steps > 10000) {
			hx_puts("? LOOP\n");
			return 1;
		}
		if (jump >= 0) {
			pc = find_line(jump);
			if (pc < 0) {
				hx_printf("? UNDEFINED %d\n", jump);
				return 1;
			}
		} else {
			pc++;
		}
	}
	return 0;
}

static int save_program(const char *path)
{
	static char file[BASIC_FILE];
	int i, used = 0;

	for (i = 0; i < BASIC_LINES && program[i].text[0]; i++) {
		char line[BASIC_TEXT + 16];
		int n = 0, number = program[i].number, j;

		n = 0;
		while (number) {
			line[n++] = (char)('0' + number % 10);
			number /= 10;
		}
		for (j = 0; j < n / 2; j++) {
			char c = line[j];
			line[j] = line[n - j - 1];
			line[n - j - 1] = c;
		}
		line[n++] = ' ';
		for (j = 0; program[i].text[j] && n < (int)sizeof(line) - 2; j++)
			line[n++] = program[i].text[j];
		line[n++] = '\n';
		if (used + n >= BASIC_FILE)
			return -1;
		memcpy(file + used, line, n);
		used += n;
	}
	return (int)hx_write_file(path, file, (hx_size)used);
}

static int load_program(const char *path)
{
	static char file[BASIC_FILE];
	long n = hx_read_file(path, file, sizeof(file));
	char *p = file;

	if (n < 0)
		return (int)n;
	memset(program, 0, sizeof(program));
	while (*p) {
		char *end = p;
		int number;

		while (*end && *end != '\n')
			end++;
		if (*end)
			*end++ = '\0';
		if (parse_int(&p, &number)) {
			p = skip_space(p);
			store_line(number, p);
		}
		p = end;
	}
	return 0;
}

static void help(void)
{
	hx_puts("Commands: LIST NEW RUN SAVE LOAD HELP BYE/QUIT/Q\n"
		"Lines: 10 PRINT \"HELLO\" | 20 GOTO 10\n"
		"Statements: PRINT, LET, IF ... THEN, GOTO, END\n");
}

int main(int argc, char **argv)
{
	(void)argc;
	(void)argv;
	hx_puts("\x1b[2J\x1b[H"
		"hiX BASIC 0.1 - Commodore mode\n"
		"Integer programs, HIXFS SAVE/LOAD\n"
		"READY.\n");
	help();
	for (;;) {
		char *p;
		int number;

		if (!read_line("> "))
			break;
		p = input;
		if (!*p)
			continue;
		if (parse_int(&p, &number)) {
			p = skip_space(p);
			store_line(number, p);
			continue;
		}
		if (word_is(p, "LIST")) {
			list_program();
		} else if (word_is(p, "NEW")) {
			memset(program, 0, sizeof(program));
			memset(variables, 0, sizeof(variables));
		} else if (word_is(p, "RUN")) {
			run_program();
		} else if (word_is(p, "HELP")) {
			help();
		} else if (word_is(p, "BYE") || word_is(p, "EXIT") ||
			   word_is(p, "QUIT") || word_is(p, "Q")) {
			break;
		} else if (word_is(p, "SAVE")) {
			p += 4;
			p = skip_space(p);
			if (*p == '"')
				p++;
			stop_quote(p);
			if (save_program(p) < 0)
				hx_puts("? SAVE ERROR\n");
		} else if (word_is(p, "LOAD")) {
			p += 4;
			p = skip_space(p);
			if (*p == '"')
				p++;
			stop_quote(p);
			if (load_program(p) < 0)
				hx_puts("? LOAD ERROR\n");
		} else if (!execute_line(p, &(int){ -1 })) {
			hx_puts("? SYNTAX ERROR\n");
		}
	}
	hx_puts("BYE\n");
	return 0;
}
