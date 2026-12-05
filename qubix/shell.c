// SPDX-License-Identifier: GPL-2.0-only
/*
 * qubix: the hix shell. A normal process: it only uses libq (int 0x80), the
 * same way a program on a real disk would.
 *
 * It reads the keyboard in raw mode and edits the line itself (history, cursor
 * keys, Tab completion; see shlib.c), understands quotes, $variables, `;`
 * `&&` `||`, keeps a working directory, and runs built-in commands from one
 * table. Programs from the qubix program table are started with `run`.
 */
#include <hix/kernel.h>
#include <hix/bootconfig.h>
#include <qubix/libq.h>
#include <qubix/crypto.h>
#include <qubix/hixfetch.h>
#include <qubix/proc.h>
#include <qubix/shlib.h>
#include <qubix/tty.h>
#include <qubix/syscall.h>
#include <hix/netabi.h>
#include <steel/steel.h>
#include <gantry/tweak.h>

#define COLS		80
#define PATH_MAX_LEN	96
#define DIR_MAX_ENTRIES	64

#define C_RESET		"\x1b[0m"
#define C_BOLD		"\x1b[1;37m"
#define C_GREEN		"\x1b[1;32m"
#define C_CYAN		"\x1b[1;36m"
#define C_RED		"\x1b[1;31m"
#define C_SNOW		"\x1b[1;37m"
#define C_DIM		"\x1b[0;37m"

static struct sh_vars vars;
static struct sh_edit edit;
static struct sh_parsed parsed;
static char cwd[PATH_MAX_LEN] = "/";
static int last_status;
static bool want_exit;

#define SHELL_SNOW_FLAKES	28
#define SHELL_SNOW_ROWS		21
#define SHELL_SCREEN_ROWS	25

struct shell_flake {
	int x, y, speed;
};

static struct shell_flake shell_flakes[SHELL_SNOW_FLAKES];
static char shell_snow_ground[COLS + 1];
static char shell_snow_under[SHELL_SNOW_FLAKES];
static steel_cell_t shell_snow_screen[COLS * SHELL_SCREEN_ROWS];
static unsigned long shell_snow_seed = 0x51f15eau;

static unsigned long shell_snow_rand(void)
{
	shell_snow_seed = shell_snow_seed * 1664525u + 1013904223u;
	return shell_snow_seed;
}

static void shell_snow_at(int row, int col, char glyph)
{
	q_printf("\x1b[%d;%dH" C_SNOW "%c" C_RESET, row, col, glyph);
}

static char shell_snow_cell(int row, int col)
{
	char ch = (char)(shell_snow_screen[row * COLS + col] & 0xff);

	return ch >= ' ' ? ch : ' ';
}

static bool shell_snow_snapshot(void)
{
	return q_steelctl(STEEL_CTL_CONSOLE_GET, (long)shell_snow_screen,
			  COLS, SHELL_SCREEN_ROWS) == 0;
}

static void shell_snow_arm(void)
{
	if (!shell_snow_snapshot())
		memset(shell_snow_screen, 0xff, sizeof(shell_snow_screen));
	memset(shell_snow_under, 0, sizeof(shell_snow_under));
}

static void shell_snow_clear(void)
{
	int i;

	q_puts("\x1b" "7");
	for (i = 0; i < (int)ARRAY_SIZE(shell_flakes); i++)
		if (shell_snow_under[i])
			shell_snow_at(shell_flakes[i].y, shell_flakes[i].x, ' ');
	for (i = 0; i < COLS; i++)
		if (shell_snow_ground[i] != ' ')
			shell_snow_at(SHELL_SNOW_ROWS + 1, i + 1, ' ');
	memset(shell_snow_ground, ' ', sizeof(shell_snow_ground));
	memset(shell_snow_under, ' ', sizeof(shell_snow_under));
	q_puts("\x1b" "8");
}

static void shell_snow_start(void)
{
	int i;

	shell_snow_clear();
	for (i = 0; i < (int)ARRAY_SIZE(shell_flakes); i++) {
		shell_flakes[i].x = 1 + (int)(shell_snow_rand() % (COLS - 1));
		shell_flakes[i].y = 1 + (int)(shell_snow_rand() % SHELL_SNOW_ROWS);
		shell_flakes[i].speed = 1 + (int)(shell_snow_rand() % 2);
		shell_snow_under[i] = 0;
	}
}

static void shell_snow_tick(void)
{
	int i, x;

	q_puts("\x1b" "7");
	for (i = 0; i < (int)ARRAY_SIZE(shell_flakes); i++)
		if (shell_snow_under[i])
			shell_snow_at(shell_flakes[i].y, shell_flakes[i].x, ' ');
	for (x = 0; x < COLS; x++)
		if (shell_snow_ground[x] != ' ')
			shell_snow_at(SHELL_SNOW_ROWS + 1, x + 1, ' ');
	if (!shell_snow_snapshot()) {
		q_puts("\x1b" "8");
		return;
	}
	for (i = 0; i < (int)ARRAY_SIZE(shell_flakes); i++) {
		struct shell_flake *flake = &shell_flakes[i];

		flake->y += flake->speed;
		if (flake->y > SHELL_SNOW_ROWS) {
			if (shell_snow_cell(SHELL_SNOW_ROWS, flake->x - 1) == ' ')
				shell_snow_ground[flake->x - 1] = '.';
			flake->x = 1 + (int)(shell_snow_rand() % (COLS - 1));
			flake->y = 1;
			flake->speed = 1 + (int)(shell_snow_rand() % 2);
		}
		if (shell_snow_cell(flake->y - 1, flake->x - 1) == ' ') {
			shell_snow_under[i] = 1;
			shell_snow_at(flake->y, flake->x, '*');
		} else {
			shell_snow_under[i] = 0;
		}
	}
	q_puts(C_SNOW);
	for (x = 0; x < COLS; x++)
		if (shell_snow_ground[x] == '.')
			shell_snow_at(SHELL_SNOW_ROWS + 1, x + 1, '.');
	q_puts(C_RESET);
	q_puts("\x1b" "8");
}

/* ---- small helpers --------------------------------------------------- */

static void print_sysctl(const char *name)
{
	static char buf[2048];
	long n = q_sysctl(name, buf, sizeof(buf));

	if (n < 0)
		q_printf("sysctl: %s: error %ld\n", name, n);
	else
		q_write(1, buf, (size_t)n);
}

static unsigned long sysctl_num(const char *name)
{
	char buf[32] = "0";

	q_sysctl(name, buf, sizeof(buf));
	return simple_strtoul(buf, NULL, 10);
}

/* @path against the working directory; reports an error and returns false */
static bool full_path(const char *cmd, const char *path, char *out)
{
	if (sh_resolve(cwd, path, out, PATH_MAX_LEN)) {
		q_printf("%s: %s: path too long\n", cmd, path);
		return false;
	}
	return true;
}

static bool is_dir(const char *abs)
{
	struct dirent_rec rec;

	return q_readdir(abs, &rec, 1) >= 0;
}

static void banner(void)
{
	if (hix_boot.splash) {
		/* the splash already showed the logo; keep the header compact */
		print_sysctl("kern.version");
		q_puts("\nType 'help' for the command list; Tab completes, "
		       "Up/Down recall.\n\n");
	} else {
		q_puts(C_CYAN
		       "  _     _      \n"
		       " | |__ (_)_  __\n"
		       " | '_ \\| \\ \\/ /   " C_BOLD "hix" C_CYAN " - hi is not unix\n"
		       " | | | | |>  <    " C_RESET "aether " C_CYAN "+" C_RESET " qubix "
		       C_CYAN "+" C_RESET " steel\n"
		       C_CYAN " |_| |_|_/_/\\_\\\n" C_RESET "\n");
		print_sysctl("kern.version");
		q_puts("\nType 'help' for the command list; Tab completes, "
		       "Up/Down recall.\n\n");
	}
}

/* ---- file commands --------------------------------------------------- */

static struct dirent_rec recs[DIR_MAX_ENTRIES];

static int cmp_recs(const struct dirent_rec *a, const struct dirent_rec *b)
{
	/* directories first, then by name */
	if ((a->type == VT_DIR) != (b->type == VT_DIR))
		return a->type == VT_DIR ? -1 : 1;
	return strcmp(a->name, b->name);
}

static void sort_recs(long n)
{
	long i, j;
	struct dirent_rec tmp;

	for (i = 1; i < n; i++) {
		tmp = recs[i];
		for (j = i; j > 0 && cmp_recs(&tmp, &recs[j - 1]) < 0; j--)
			recs[j] = recs[j - 1];
		recs[j] = tmp;
	}
}

static int cmd_ls(int argc, char **argv)
{
	bool lng = false;
	const char *target = NULL;
	char abs[PATH_MAX_LEN];
	long n, i;
	int a, col = 0;

	for (a = 1; a < argc; a++) {
		if (!strcmp(argv[a], "-l"))
			lng = true;
		else
			target = argv[a];
	}
	if (!full_path("ls", target ? target : ".", abs))
		return 1;
	n = q_readdir(abs, recs, DIR_MAX_ENTRIES);
	if (n < 0) {
		q_printf("ls: %s: error %ld\n", abs, n);
		return 1;
	}
	sort_recs(n);
	for (i = 0; i < n; i++) {
		const struct dirent_rec *r = &recs[i];

		if (lng) {
			if (r->type == VT_DIR)
				q_printf("d %8s  " C_CYAN "%s/" C_RESET "\n", "-",
					 r->name);
			else if (r->type == VT_CHR)
				q_printf("c %8s  " C_GREEN "%s" C_RESET "\n", "-",
					 r->name);
			else
				q_printf("- %8u  %s\n", r->size, r->name);
			continue;
		}
		/* columns of 20 */
		{
			const char *color = r->type == VT_DIR ? C_CYAN :
					    r->type == VT_CHR ? C_GREEN : "";
			int len = (int)strlen(r->name) + (r->type == VT_DIR);

			q_printf("%s%s%s" C_RESET "%*s", color, r->name,
				 r->type == VT_DIR ? "/" : "", len < 20 ? 20 - len : 1,
				 "");
		}
		if (++col == COLS / 20) {
			q_puts("\n");
			col = 0;
		}
	}
	if (col)
		q_puts("\n");
	return 0;
}

static int cmd_cd(int argc, char **argv)
{
	char abs[PATH_MAX_LEN];

	if (!full_path("cd", argc > 1 ? argv[1] : "/", abs))
		return 1;
	if (!is_dir(abs)) {
		q_printf("cd: %s: not a directory\n", abs);
		return 1;
	}
	strlcpy(cwd, abs, sizeof(cwd));
	sh_var_set(&vars, "PWD", cwd);
	return 0;
}

static int cmd_pwd(int argc, char **argv)
{
	q_printf("%s\n", cwd);
	return 0;
}

static int cat_fd(long fd)
{
	char buf[256];
	long n;

	while ((n = q_read((int)fd, buf, sizeof(buf))) > 0)
		q_write(1, buf, (size_t)n);
	return 0;
}

static int cmd_cat(int argc, char **argv)
{
	int a, rc = 0;

	if (argc < 2) {
		q_puts("usage: cat <file>...\n");
		return 1;
	}
	for (a = 1; a < argc; a++) {
		char abs[PATH_MAX_LEN];
		long fd;

		if (!full_path("cat", argv[a], abs))
			return 1;
		fd = q_open(abs, O_RDONLY);
		if (fd < 0) {
			q_printf("cat: %s: error %ld\n", argv[a], fd);
			rc = 1;
			continue;
		}
		cat_fd(fd);
		q_close((int)fd);
	}
	return rc;
}

static int cmd_echo(int argc, char **argv)
{
	int i, end = argc;
	bool append = false, redirect = false;
	long fd = 1;

	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], ">") || !strcmp(argv[i], ">>")) {
			append = argv[i][1] == '>';
			redirect = true;
			end = i;
			break;
		}
	}
	if (redirect) {
		char abs[PATH_MAX_LEN];

		if (end + 1 >= argc) {
			q_puts("echo: missing file name\n");
			return 1;
		}
		if (!full_path("echo", argv[end + 1], abs))
			return 1;
		fd = q_open(abs, O_WRONLY | O_CREAT |
			    (append ? O_APPEND : O_TRUNC));
		if (fd < 0) {
			q_printf("echo: %s: error %ld\n", argv[end + 1], fd);
			return 1;
		}
	}
	for (i = 1; i < end; i++) {
		q_write((int)fd, argv[i], strlen(argv[i]));
		q_write((int)fd, i + 1 < end ? " " : "\n", 1);
	}
	if (end == 1)
		q_write((int)fd, "\n", 1);
	if (fd != 1)
		q_close((int)fd);
	return 0;
}

static int cmd_mkdir(int argc, char **argv)
{
	char abs[PATH_MAX_LEN];
	long r;

	if (argc < 2) {
		q_puts("usage: mkdir <dir>\n");
		return 1;
	}
	if (!full_path("mkdir", argv[1], abs))
		return 1;
	r = q_mkdir(abs);
	if (r)
		q_printf("mkdir: %s: error %ld\n", argv[1], r);
	return r ? 1 : 0;
}

static int cmd_rm(int argc, char **argv)
{
	char abs[PATH_MAX_LEN];
	long r;

	if (argc < 2) {
		q_puts("usage: rm <path>\n");
		return 1;
	}
	if (!full_path("rm", argv[1], abs))
		return 1;
	r = q_unlink(abs);
	if (r)
		q_printf("rm: %s: error %ld\n", argv[1], r);
	return r ? 1 : 0;
}

static int cmd_touch(int argc, char **argv)
{
	char abs[PATH_MAX_LEN];
	long fd;

	if (argc < 2) {
		q_puts("usage: touch <file>\n");
		return 1;
	}
	if (!full_path("touch", argv[1], abs))
		return 1;
	fd = q_open(abs, O_WRONLY | O_CREAT | O_APPEND);
	if (fd < 0) {
		q_printf("touch: %s: error %ld\n", argv[1], fd);
		return 1;
	}
	q_close((int)fd);
	return 0;
}

static int copy_file(const char *cmd, const char *from, const char *to)
{
	char a[PATH_MAX_LEN], b[PATH_MAX_LEN], buf[256];
	long in, out, n;

	if (!full_path(cmd, from, a) || !full_path(cmd, to, b))
		return 1;
	in = q_open(a, O_RDONLY);
	if (in < 0) {
		q_printf("%s: %s: error %ld\n", cmd, from, in);
		return 1;
	}
	if (is_dir(b)) {
		/* copying into a directory keeps the file name */
		const char *base = strrchr(a, '/');
		size_t l = strlen(b);

		snprintf(b + l, sizeof(b) - l, "%s%s", l > 1 ? "/" : "",
			 base ? base + 1 : a);
	}
	out = q_open(b, O_WRONLY | O_CREAT | O_TRUNC);
	if (out < 0) {
		q_printf("%s: %s: error %ld\n", cmd, to, out);
		q_close((int)in);
		return 1;
	}
	while ((n = q_read((int)in, buf, sizeof(buf))) > 0)
		q_write((int)out, buf, (size_t)n);
	q_close((int)in);
	q_close((int)out);
	return 0;
}

static int cmd_cp(int argc, char **argv)
{
	if (argc < 3) {
		q_puts("usage: cp <from> <to>\n");
		return 1;
	}
	return copy_file("cp", argv[1], argv[2]);
}

static int cmd_install(int argc, char **argv)
{
	const char *base;
	char target[PATH_MAX_LEN];

	if (argc < 2 || argc > 3) {
		q_puts("usage: install <file> [game-name]\n");
		return 1;
	}
	base = strrchr(argv[1], '/');
	base = base ? base + 1 : argv[1];
	if (!base[0] || strchr(argc == 3 ? argv[2] : base, '/') ||
	    strlen(argc == 3 ? argv[2] : base) > VFS_NAME_MAX) {
		q_puts("install: invalid game name\n");
		return 1;
	}
	snprintf(target, sizeof(target), "/games/%s",
		 argc == 3 ? argv[2] : base);
	if (!is_dir("/games")) {
		q_puts("install: /games is not mounted\n");
		return 1;
	}
	return copy_file("install", argv[1], target);
}

static int cmd_mv(int argc, char **argv)
{
	char abs[PATH_MAX_LEN];

	if (argc < 3) {
		q_puts("usage: mv <from> <to>\n");
		return 1;
	}
	if (copy_file("mv", argv[1], argv[2]))
		return 1;
	if (!full_path("mv", argv[1], abs))
		return 1;
	return q_unlink(abs) ? 1 : 0;
}

/* wc, head and grep read a file whole: files in the memory VFS are small */
static long slurp(const char *cmd, const char *path, char *buf, size_t size)
{
	char abs[PATH_MAX_LEN];
	long fd, n, total = 0;

	if (!full_path(cmd, path, abs))
		return -1;
	fd = q_open(abs, O_RDONLY);
	if (fd < 0) {
		q_printf("%s: %s: error %ld\n", cmd, path, fd);
		return -1;
	}
	while (total < (long)size - 1 &&
	       (n = q_read((int)fd, buf + total, size - 1 - total)) > 0)
		total += n;
	q_close((int)fd);
	buf[total] = '\0';
	return total;
}

static char filebuf[8192];

static int cmd_wc(int argc, char **argv)
{
	long n, lines = 0, words = 0, i;
	bool in_word = false;

	if (argc < 2) {
		q_puts("usage: wc <file>\n");
		return 1;
	}
	n = slurp("wc", argv[1], filebuf, sizeof(filebuf));
	if (n < 0)
		return 1;
	for (i = 0; i < n; i++) {
		char c = filebuf[i];

		if (c == '\n')
			lines++;
		if (c == ' ' || c == '\n' || c == '\t') {
			in_word = false;
		} else if (!in_word) {
			in_word = true;
			words++;
		}
	}
	q_printf("%ld %ld %ld %s\n", lines, words, n, argv[1]);
	return 0;
}

static int cmd_head(int argc, char **argv)
{
	long want = 10, n, seen = 0, i;
	const char *file = NULL;
	int a;

	for (a = 1; a < argc; a++) {
		if (!strcmp(argv[a], "-n") && a + 1 < argc)
			want = (long)simple_strtoul(argv[++a], NULL, 10);
		else
			file = argv[a];
	}
	if (!file) {
		q_puts("usage: head [-n lines] <file>\n");
		return 1;
	}
	n = slurp("head", file, filebuf, sizeof(filebuf));
	if (n < 0)
		return 1;
	for (i = 0; i < n && seen < want; i++) {
		q_write(1, &filebuf[i], 1);
		if (filebuf[i] == '\n')
			seen++;
	}
	return 0;
}

static int cmd_grep(int argc, char **argv)
{
	char *p, *line;
	long n;
	int found = 0;

	if (argc < 3) {
		q_puts("usage: grep <text> <file>\n");
		return 1;
	}
	n = slurp("grep", argv[2], filebuf, sizeof(filebuf));
	if (n < 0)
		return 1;
	for (line = filebuf; *line; line = p ? p + 1 : line + strlen(line)) {
		p = strchr(line, '\n');
		if (p)
			*p = '\0';
		if (strstr(line, argv[1])) {
			q_printf("%s\n", line);
			found++;
		}
		if (!p)
			break;
	}
	return found ? 0 : 1;
}

/* ---- system commands ------------------------------------------------- */

static int cmd_uname(int argc, char **argv)
{
	print_sysctl(argc > 1 ? "kern.version" : "kern.ostype");
	q_puts("\n");
	return 0;
}

static int cmd_hixfetch(int argc, char **argv)
{
	static char text[1024];

	hixfetch_text(text, sizeof(text));
	q_puts(text);
	return 0;
}

static int cmd_kill(int argc, char **argv)
{
	long pid, r;
	char *s;

	if (argc < 2) {
		q_puts("usage: kill <pid>\n");
		return 1;
	}
	s = argv[1];
	pid = 0;
	for (; *s >= '0' && *s <= '9'; s++)
		pid = pid * 10 + (*s - '0');
	if (*s || pid <= 0) {
		q_printf("kill: bad pid '%s'\n", argv[1]);
		return 1;
	}
	r = q_kill(pid, 15);
	if (r == -ESRCH)
		q_printf("kill: no process %ld\n", pid);
	else if (r == -EPERM)
		q_printf("kill: process %ld may not be killed\n", pid);
	else if (r < 0)
		q_printf("kill: error %ld\n", r);
	return r ? 1 : 0;
}

static int cmd_uptime(int argc, char **argv)
{
	unsigned long s = sysctl_num("kern.uptime");

	q_printf("up %lu:%02lu:%02lu\n", s / 3600, s % 3600 / 60, s % 60);
	return 0;
}

static int cmd_crypto(int argc, char **argv)
{
	long r = hix_crypto_selftest();

	if (r == -ENOSYS) {
		q_puts("crypto: unavailable\n");
		return 1;
	}
	if (r) {
		q_printf("crypto: self-test FAILED (%ld)\n", r);
		return 1;
	}
	q_puts("crypto: ChaCha20-Poly1305 self-test ok (C, ring 0)\n");
	return 0;
}

static int cmd_date(int argc, char **argv)
{
	long t = q_time(), days, secs;
	long y, m, d;
	long z, era, doe, yoe, doy, mp;

	if (t < 0) {
		q_puts("date: no clock\n");
		return 1;
	}
	days = t / 86400;
	secs = t % 86400;
	/* civil-from-days */
	z = days + 719468;
	era = z / 146097;
	doe = z - era * 146097;
	yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	y = yoe + era * 400;
	doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	mp = (5 * doy + 2) / 153;
	d = doy - (153 * mp + 2) / 5 + 1;
	m = mp < 10 ? mp + 3 : mp - 9;
	y += m <= 2;
	q_printf("%04ld-%02ld-%02ld %02ld:%02ld:%02ld UTC\n", y, m, d,
		 secs / 3600, secs % 3600 / 60, secs % 60);
	return 0;
}

static int cmd_mem(int argc, char **argv)
{
	unsigned long total = sysctl_num("hw.memsize") / 1024;
	unsigned long freek = sysctl_num("hw.freemem") / 1024;
	unsigned long used = total - freek;
	int bar = total ? (int)(used * 30 / total) : 0, i;

	q_printf("RAM managed: %lu KiB\nRAM free:    %lu KiB\nRAM used:    %lu KiB"
		 "  [", total, freek, used);
	for (i = 0; i < 30; i++)
		q_puts(i < bar ? "#" : ".");
	q_puts("]\n");
	print_sysctl("hix.heap");
	return 0;
}

static int cmd_ps(int argc, char **argv)
{
	print_sysctl("hix.procs");
	q_puts("\n");
	print_sysctl("hix.ps");
	return 0;
}

/* a live view of ps and memory; any key leaves */
static int cmd_top(int argc, char **argv)
{
	int key = 0;
	long n;

	q_ioctl(0, TTY_SETRAW, 1);
	q_ioctl(0, TTY_SETTIMEOUT, 1000);
	for (;;) {
		q_puts("\x1b[2J");
		cmd_uptime(0, NULL);
		cmd_mem(0, NULL);
		q_puts("\n");
		cmd_ps(0, NULL);
		q_puts("\n" C_DIM "(any key leaves top)" C_RESET);
		n = q_read(0, &key, sizeof(key));
		if (n > 0)
			break;
	}
	q_ioctl(0, TTY_SETRAW, 0);
	q_puts("\x1b[2J");
	return 0;
}

static int cmd_registry(int argc, char **argv)
{
	print_sysctl("hix.registry");
	return 0;
}

/* tweak [on|off <name>]: list the Gantry tweaks or switch one */
static int cmd_tweak(int argc, char **argv)
{
	struct kit_msg m;
	long h;

	if (argc == 1) {
		print_sysctl("hix.tweaks");
		return 0;
	}
	if (argc != 3 || (strcmp(argv[1], "on") && strcmp(argv[1], "off"))) {
		q_puts("usage: tweak [on|off <name>]\n");
		return 1;
	}
	h = Q3(SYS_gantry, GANTRY_LOOKUP, "kit.tweak", 0);
	if (h < 0) {
		q_puts("tweak: kit.tweak is not available\n");
		return 1;
	}
	snprintf(m.data, sizeof(m.data), "%s=%s", argv[2], argv[1]);
	m.len = strlen(m.data) + 1;
	h = Q3(SYS_gantry, GANTRY_CALL, (long)(h | (KIT_TWEAK_SET << 16)), &m);
	if (h < 0) {
		q_printf("tweak: %s: error %ld\n", argv[2], h);
		return 1;
	}
	return 0;
}

static int cmd_devtree(int argc, char **argv)
{
	print_sysctl("hix.devtree");
	return 0;
}

static int cmd_irqs(int argc, char **argv)
{
	print_sysctl("hix.irqs");
	return 0;
}

static int cmd_dmesg(int argc, char **argv)
{
	static char log[16384];

	q_sysctl("hix.dmesg", log, sizeof(log));
	q_puts(log);
	return 0;
}

static int cmd_sysctl(int argc, char **argv)
{
	if (argc < 2) {
		q_puts("usage: sysctl <kern.ostype|kern.version|kern.cmdline|"
		       "hix.boot|hix.ps|hix.heap|...>\n");
		return 1;
	}
	print_sysctl(argv[1]);
	q_puts("\n");
	return 0;
}

static int cmd_progs(int argc, char **argv)
{
	int i;

	for (i = 0; i < qprogs_count; i++)
		q_printf("  %-12s %s\n", qprogs[i].name, qprogs[i].help);
	return 0;
}

static long spawn_and_wait(const char *cmd, int *status)
{
	long pid = q_spawn(cmd);

	*status = 0;
	if (pid < 0)
		return pid;
	q_wait4(pid, status);
	return pid;
}

static int cmd_run(int argc, char **argv)
{
	char cmd[SH_LINE_MAX] = "";
	int i, status;
	long pid;

	if (argc < 2) {
		q_puts("usage: run <program> [args]   ('progs' lists them)\n");
		return 1;
	}
	for (i = 1; i < argc; i++) {
		strlcpy(cmd + strlen(cmd), argv[i], sizeof(cmd) - strlen(cmd));
		if (i + 1 < argc)
			strlcpy(cmd + strlen(cmd), " ", sizeof(cmd) - strlen(cmd));
	}
	pid = spawn_and_wait(cmd, &status);
	if (pid < 0) {
		q_printf("run: %s: error %ld\n", cmd, pid);
		return 1;
	}
	if (status)
		q_printf("[pid %ld exited with %d]\n", pid, status);
	return status;
}

static int cmd_splash(int argc, char **argv)
{
	char cmd[48] = "splash";
	int status;
	long pid;

	if (argc > 2) {
		q_puts("usage: splash [seconds]\n");
		return 1;
	}
	if (argc > 1) {
		strlcpy(cmd + strlen(cmd), " ", sizeof(cmd));
		strlcpy(cmd + strlen(cmd), argv[1], sizeof(cmd) - strlen(cmd));
	}
	pid = spawn_and_wait(cmd, &status);
	if (pid < 0) {
		q_printf("splash: error %ld\n", pid);
		return 1;
	}
	return status;
}

static int cmd_screensaver(int argc, char **argv)
{
	char cmd[64] = "screensaver";
	int status;
	long pid;

	if (argc > 2) {
		q_puts("usage: screensaver [stars|matrix|clock|blank]\n");
		return 1;
	}
	if (argc > 1) {
		strlcpy(cmd + strlen(cmd), " ", sizeof(cmd));
		strlcpy(cmd + strlen(cmd), argv[1], sizeof(cmd) - strlen(cmd));
	}
	pid = spawn_and_wait(cmd, &status);
	if (pid < 0) {
		q_printf("screensaver: error %ld\n", pid);
		return 1;
	}
	return status;
}

static int cmd_ipc(int argc, char **argv)
{
	int st;
	long srv = q_spawn("ipcsrv"), cli;

	if (srv < 0) {
		q_printf("ipc: %ld\n", srv);
		return 1;
	}
	cli = q_spawn("ipccli");
	if (cli >= 0)
		q_wait4(cli, &st);
	q_wait4(srv, &st);
	return 0;
}

static int run_desk(const char *program)
{
	char cmd[48] = "desk ";
	int status;
	long pid;

	strlcpy(cmd + 5, program, sizeof(cmd) - 5);
	pid = spawn_and_wait(cmd, &status);
	if (pid < 0) {
		q_printf("desk: error %ld\n", pid);
		return 1;
	}
	if (status)
		q_printf("[desk exited with %d]\n", status);
	return status;
}

static int cmd_desk(int argc, char **argv)
{
	return run_desk(argc > 1 ? argv[1] : "");
}

static int cmd_gfx(int argc, char **argv)
{
	q_steelctl(STEEL_CTL_DEMO, 0, 0, 0);
	return 0;
}

static int cmd_clear(int argc, char **argv)
{
	q_puts("\x1b[2J");
	return 0;
}

static int cmd_sleep(int argc, char **argv)
{
	q_sleep_ms((argc > 1 ? simple_strtoul(argv[1], NULL, 10) : 1) * 1000);
	return 0;
}

static int cmd_crash(int argc, char **argv)
{
	q_puts("writing to address 0...\n");
	*(volatile int *)0 = 1;
	return 0;
}

static int cmd_panic(int argc, char **argv)
{
	q_reboot(RB_PANIC);
	return 0;
}

static int cmd_reboot(int argc, char **argv)
{
	q_reboot(RB_AUTOBOOT);
	return 0;
}

static int cmd_halt(int argc, char **argv)
{
	q_reboot(RB_HALT);
	return 0;
}

static int cmd_exit(int argc, char **argv)
{
	want_exit = true;
	return 0;
}

static int cmd_true(int argc, char **argv)
{
	return 0;
}

static int cmd_false(int argc, char **argv)
{
	return 1;
}

/* ---- shell state commands -------------------------------------------- */

static int cmd_set(int argc, char **argv)
{
	int i;

	if (argc == 1) {
		for (i = 0; i < vars.n; i++)
			q_printf("%s=%s\n", vars.name[i], vars.val[i]);
		return 0;
	}
	for (i = 1; i < argc; i++) {
		char *eq = strchr(argv[i], '=');

		if (!eq || eq == argv[i]) {
			q_puts("usage: set NAME=value ...\n");
			return 1;
		}
		*eq = '\0';
		if (sh_var_set(&vars, argv[i], eq + 1)) {
			q_printf("set: cannot set %s\n", argv[i]);
			return 1;
		}
	}
	return 0;
}

static int cmd_unset(int argc, char **argv)
{
	int i;

	for (i = 1; i < argc; i++)
		sh_var_unset(&vars, argv[i]);
	return 0;
}

static int cmd_history(int argc, char **argv)
{
	int i;

	for (i = edit.nhist - 1; i >= 0; i--)
		q_printf("%3d  %s\n", edit.nhist - i, edit.hist[i]);
	return 0;
}

static int cmd_wifi(int argc, char **argv)
{
	struct hix_wifi_cfg cfg;
	struct hix_net_req req;
	char buf[256];
	long r;

	memset(&cfg, 0, sizeof(cfg));
	memset(&req, 0, sizeof(req));
	req.abi = HIX_NET_ABI;

	if (argc < 2 || strcmp(argv[1], "status") == 0) {
		req.buf = &cfg;
		req.len = sizeof(cfg);
		r = qubix_sys_net(HIX_NET_OP_WIFI_STATUS, &req);
		if (r < 0) {
			q_printf("wifi: error %ld\n", r);
			return 1;
		}
		if (cfg.state == HIX_WIFI_STATE_CONNECTED)
			q_printf("wifi: connected ssid='%s' login='%s' rssi=%u\n",
				 cfg.ssid, cfg.login[0] ? cfg.login : "-",
				 cfg.rssi);
		else
			q_puts("wifi: disconnected\n");
		return 0;
	}
	if (strcmp(argv[1], "connect") == 0) {
		if (argc < 3) {
			q_puts("usage: wifi connect <ssid> [login] [password]\n");
			return 1;
		}
		strlcpy(cfg.ssid, argv[2], sizeof(cfg.ssid));
		if (argc >= 4)
			strlcpy(cfg.login, argv[3], sizeof(cfg.login));
		if (argc >= 5)
			strlcpy(cfg.password, argv[4], sizeof(cfg.password));
		req.buf = &cfg;
		req.len = sizeof(cfg);
		r = qubix_sys_net(HIX_NET_OP_WIFI_CONNECT, &req);
		if (r < 0) {
			q_printf("wifi: connect failed (%ld)\n", r);
			return 1;
		}
		q_printf("wifi: connected to '%s'\n", cfg.ssid);
		return 0;
	}
	if (strcmp(argv[1], "disconnect") == 0) {
		qubix_sys_net(HIX_NET_OP_WIFI_DISCONNECT, &req);
		q_puts("wifi: disconnected\n");
		return 0;
	}
	if (strcmp(argv[1], "send") == 0 && argc >= 3) {
		req.buf = argv[2];
		req.len = (unsigned int)strlen(argv[2]);
		r = qubix_sys_net(HIX_NET_OP_SEND, &req);
		if (r < 0) {
			q_printf("wifi: send failed (%ld)\n", r);
			return 1;
		}
		q_printf("wifi: sent %ld bytes\n", r);
		return 0;
	}
	if (strcmp(argv[1], "recv") == 0) {
		req.buf = buf;
		req.len = sizeof(buf) - 1;
		r = qubix_sys_net(HIX_NET_OP_RECV, &req);
		if (r <= 0) {
			q_puts("wifi: no data\n");
			return 0;
		}
		buf[r] = '\0';
		q_printf("wifi: recv %ld bytes: %s\n", r, buf);
		return 0;
	}
	q_puts("usage: wifi [status|connect <ssid> [login] [pass]|disconnect|send <txt>|recv]\n");
	return 1;
}

static int cmd_fps(int argc, char **argv)
{
	struct steel_frame_stats st;

	if (argc >= 2) {
		if (strcmp(argv[1], "off") == 0) {
			steel_set_fps_limit(0);
		} else {
			long v = 0;
			const char *p = argv[1];

			while (*p >= '0' && *p <= '9')
				v = v * 10 + (*p++ - '0');
			steel_set_fps_limit((u32)v);
		}
	}
	steel_get_frame_stats(&st);
	q_printf("steel: fps_limit=%u delay=%ums presented=%u dropped=%u\n",
		 st.fps_limit, st.frame_delay_ms,
		 st.frames_presented, st.frames_dropped);
	return 0;
}

static void run_line(const char *line);

static int cmd_demo(int argc, char **argv)
{
	char abs[PATH_MAX_LEN];
	char line[SH_LINE_MAX];
	const char *path = argc > 1 ? argv[1] : "/bin/demo.hix";
	long fd, n;
	int len = 0, rc = 0;

	if (argc > 2) {
		q_puts("usage: demo [file]\n");
		return 1;
	}
	if (!full_path("demo", path, abs))
		return 1;
	fd = q_open(abs, O_RDONLY);
	if (fd < 0) {
		q_printf("demo: %s: error %ld\n", path, fd);
		return 1;
	}
	for (;;) {
		char c;

		n = q_read((int)fd, &c, 1);
		if (n < 0) {
			q_printf("demo: %s: read error %ld\n", path, n);
			rc = 1;
			break;
		}
		if (!n || c == '\n') {
			int start = 0;
			bool ran = false;

			line[len] = '\0';
			while (line[start] == ' ' || line[start] == '\t')
				start++;
			if (line[start] && line[start] != '#') {
				run_line(line + start);
				ran = true;
			}
			if (ran && last_status) {
				q_printf("demo: stopped with status %d\n", last_status);
				rc = last_status;
				break;
			}
			len = 0;
			if (!n)
				break;
			continue;
		}
		if (c == '\r')
			continue;
		if (len + 1 >= (int)sizeof(line)) {
			q_puts("demo: line too long\n");
			rc = 1;
			break;
		}
		line[len++] = c;
	}
	q_close((int)fd);
	return rc;
}

static int cmd_help(int argc, char **argv);

/* ---- the command table ----------------------------------------------- */

struct builtin {
	const char *name;
	int (*fn)(int argc, char **argv);
	const char *help;
};

static const struct builtin builtins[] = {
	{ "help", cmd_help, "this list" },
	{ "uname", cmd_uname, "uname [-a]: system name" },
	{ "uptime", cmd_uptime, "time since boot" },
	{ "crypto", cmd_crypto, "run the C ChaCha20-Poly1305 self-test" },
	{ "hixfetch", cmd_hixfetch, "a logo and facts about the system" },
	{ "kill", cmd_kill, "kill <pid>: end a process (at its next system call)" },
	{ "date", cmd_date, "date and time (UTC)" },
	{ "mem", cmd_mem, "memory and heap statistics" },
	{ "free", cmd_mem, "same as mem" },
	{ "ps", cmd_ps, "tasks, threads and qubix processes" },
	{ "top", cmd_top, "live ps and memory; any key leaves" },
	{ "devtree", cmd_devtree, "tree of drivers" },
	{ "tweak", cmd_tweak, "tweak [on|off <name>]: Gantry extensions" },
	{ "registry", cmd_registry, "the Gantry registry: platform, buses, devices, drivers" },
	{ "irqs", cmd_irqs, "interrupt counters" },
	{ "dmesg", cmd_dmesg, "kernel log (PgUp/PgDn scroll the screen)" },
	{ "sysctl", cmd_sysctl, "sysctl <name>: kern.* hw.* hix.* values" },
	{ "ls", cmd_ls, "ls [-l] [dir]: list a directory" },
	{ "cd", cmd_cd, "cd [dir]: change directory" },
	{ "pwd", cmd_pwd, "print the working directory" },
	{ "cat", cmd_cat, "cat <file>...: print files" },
	{ "echo", cmd_echo, "echo text [> file]: print or write (>> appends)" },
	{ "mkdir", cmd_mkdir, "mkdir <dir>" },
	{ "rm", cmd_rm, "rm <path>" },
	{ "touch", cmd_touch, "touch <file>: create an empty file" },
	{ "cp", cmd_cp, "cp <from> <to>" },
	{ "install", cmd_install, "install <file> [game-name]: persist a game in /games" },
	{ "mv", cmd_mv, "mv <from> <to>" },
	{ "wc", cmd_wc, "wc <file>: lines, words, bytes" },
	{ "head", cmd_head, "head [-n lines] <file>" },
	{ "grep", cmd_grep, "grep <text> <file>" },
	{ "set", cmd_set, "set [NAME=value]: variables; use $NAME and $?" },
	{ "unset", cmd_unset, "unset NAME" },
	{ "history", cmd_history, "the command history" },
	{ "progs", cmd_progs, "list the programs" },
	{ "run", cmd_run, "run <prog> [args]: run a program and wait" },
	{ "ipc", cmd_ipc, "port IPC demo: client and server processes" },
	{ "desk", cmd_desk, "desk [program]: the desktop" },
	{ "gfx", cmd_gfx, "steel graphics demo" },
	{ "fps", cmd_fps, "fps [N|off]: steel render delay / FPS limit" },
	{ "wifi", cmd_wifi, "wifi [status|connect|disconnect|send|recv]" },
	{ "demo", cmd_demo, "demo [file]: run a text script line by line" },
	{ "clear", cmd_clear, "clear the screen (Ctrl-L too)" },
	{ "splash", cmd_splash, "splash [seconds]: show the boot start screen again" },
	{ "screensaver", cmd_screensaver, "screensaver [stars|matrix|clock|blank]: idle screen" },
	{ "sleep", cmd_sleep, "sleep <seconds>" },
	{ "true", cmd_true, "do nothing, successfully" },
	{ "false", cmd_false, "do nothing, unsuccessfully" },
	{ "crash", cmd_crash, "write to address 0 (shows the fault report)" },
	{ "panic", cmd_panic, "trigger a kernel panic" },
	{ "reboot", cmd_reboot, "restart" },
	{ "halt", cmd_halt, "stop the machine" },
	{ "exit", cmd_exit, "leave the shell (init starts a new one)" },
};

static int cmd_help(int argc, char **argv)
{
	size_t i;

	if (argc >= 2) {
		for (i = 0; i < ARRAY_SIZE(builtins); i++) {
			if (strcmp(builtins[i].name, argv[1]) == 0) {
				q_printf(C_CYAN "%s" C_RESET " - %s\n",
					 builtins[i].name, builtins[i].help);
				return 0;
			}
		}
		q_printf("help: unknown command '%s'\n", argv[1]);
		return 1;
	}

	q_puts(C_CYAN "hiX Shell" C_RESET "  (use 'help <cmd>' for details)\n"
	       "------------------------------------------------------------------------\n"
	       " System : uname uptime date mem free ps top kill dmesg irqs sysctl\n"
	       "          hixfetch devtree registry tweak crypto wifi\n"
	       " Files  : ls cd pwd cat echo mkdir rm touch cp install mv wc head grep\n"
	       " Shell  : help set unset history progs run ipc demo clear sleep true false\n"
	       " Video  : desk gfx fps splash screensaver\n"
	       " Power  : crash panic reboot halt exit\n"
	       " Apps   : basic hub files notes calc clock sysinfo tasks term\n"
	       "          mines reversi snake bricks chess\n"
	       "------------------------------------------------------------------------\n"
	       " Keys   : Tab complete | Up/Dn history | Ctrl-L clear | ; && || #comm\n");
	return 0;
}

/* programs that live on the desktop can be typed like commands */
static const char * const desk_programs[] = {
	"hub", "files", "notes", "calc", "clock", "sysinfo", "tasks", "term",
	"mines", "reversi", "snake", "bricks", "chess",
};

static bool is_desk_program(const char *name)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(desk_programs); i++)
		if (!strcmp(desk_programs[i], name))
			return true;
	return false;
}

/* ---- running a line -------------------------------------------------- */

static int run_one(struct sh_cmd *c)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(builtins); i++)
		if (!strcmp(builtins[i].name, c->argv[0]))
			return builtins[i].fn(c->argc, c->argv);
	if (is_desk_program(c->argv[0]))
		return run_desk(c->argv[0]);
	{
		/* anything else is a program: built in, or an ELF in /bin */
		char cmd[SH_LINE_MAX] = "";
		int j, status;
		long pid;

		for (j = 0; j < c->argc; j++) {
			strlcpy(cmd + strlen(cmd), c->argv[j], sizeof(cmd) - strlen(cmd));
			if (j + 1 < c->argc)
				strlcpy(cmd + strlen(cmd), " ", sizeof(cmd) - strlen(cmd));
		}
		pid = spawn_and_wait(cmd, &status);
		if (pid >= 0) {
			if (status)
				q_printf("[%s exited with %d]\n", c->argv[0], status);
			return status;
		}
	}
	q_printf(C_RED "sh: %s: command not found" C_RESET "\n", c->argv[0]);
	return 127;
}

static void set_status(int status)
{
	char num[12];

	last_status = status;
	snprintf(num, sizeof(num), "%d", status);
	sh_var_set(&vars, "?", num);
}

static void run_line(const char *line)
{
	int err, i;
	bool skip = false;

	sh_var_set(&vars, "?", last_status ? "1" : "0");
	err = sh_parse(line, &parsed, &vars);
	if (err) {
		q_printf(C_RED "sh: syntax error (%s)" C_RESET "\n",
			 err == -E2BIG ? "line too complex" : "check the quotes");
		set_status(2);
		return;
	}
	for (i = 0; i < parsed.n && !want_exit; i++) {
		struct sh_cmd *c = &parsed.cmd[i];

		if (!skip)
			set_status(run_one(c));
		/* && runs the next one after success, || after failure */
		if (c->op == SH_AND)
			skip = last_status != 0;
		else if (c->op == SH_OR)
			skip = last_status == 0;
		else
			skip = false;
	}
}

/* ---- reading a line -------------------------------------------------- */

static int prompt_text(char *out, size_t size)
{
	snprintf(out, size, "%shix" C_RESET ":" C_CYAN "%s" C_RESET "$ ",
		 last_status ? C_RED : C_GREEN, cwd);
	/* visible width: "hix" ":" cwd "$ " */
	return 3 + 1 + (int)strlen(cwd) + 2;
}

static void redraw(const char *prompt)
{
	char out[320];
	size_t n = se_render(&edit, prompt, out, sizeof(out));

	q_write(1, out, n);
}

/* Tab: complete the word under the cursor */
static void complete(const char *prompt)
{
	static const char *names[DIR_MAX_ENTRIES + 64];
	static char store[DIR_MAX_ENTRIES][VFS_NAME_MAX + 2];
	char common[VFS_NAME_MAX + 2], word[PATH_MAX_LEN], dirpart[PATH_MAX_LEN];
	int start = edit.cur, n = 0, count, i;
	bool first, path_mode;
	const char *base;
	char *slash;

	while (start > 0 && edit.buf[start - 1] != ' ')
		start--;
	if (edit.cur - start >= (int)sizeof(word))
		return;
	memcpy(word, edit.buf + start, (size_t)(edit.cur - start));
	word[edit.cur - start] = '\0';
	first = true;
	for (i = 0; i < start; i++)
		if (edit.buf[i] != ' ')
			first = false;
	path_mode = !first || strchr(word, '/');

	if (!path_mode) {
		size_t k;

		for (k = 0; k < ARRAY_SIZE(builtins) && n < 120; k++)
			names[n++] = builtins[k].name;
		for (k = 0; k < ARRAY_SIZE(desk_programs) && n < 120; k++)
			names[n++] = desk_programs[k];
		base = word;
		dirpart[0] = '\0';
	} else {
		char abs[PATH_MAX_LEN];
		long cnt;

		slash = strrchr(word, '/');
		if (slash) {
			size_t dl = (size_t)(slash - word) + 1;

			memcpy(dirpart, word, dl);
			dirpart[dl] = '\0';
			base = slash + 1;
		} else {
			dirpart[0] = '\0';
			base = word;
		}
		if (sh_resolve(cwd, dirpart[0] ? dirpart : ".", abs,
			       sizeof(abs)))
			return;
		cnt = q_readdir(abs, recs, DIR_MAX_ENTRIES);
		for (i = 0; i < cnt; i++) {
			snprintf(store[i], sizeof(store[i]), "%s%s", recs[i].name,
				 recs[i].type == VT_DIR ? "/" : "");
			names[n++] = store[i];
		}
	}

	count = sh_match(base, names, n, common, sizeof(common));
	if (!count) {
		q_puts("\a");
		return;
	}
	if (count == 1 || strlen(common) > strlen(base)) {
		char text[PATH_MAX_LEN];

		snprintf(text, sizeof(text), "%s%s%s", dirpart, common,
			 count == 1 && common[strlen(common) - 1] != '/' ? " " : "");
		se_replace(&edit, start, edit.cur, text);
		redraw(prompt);
		return;
	}
	/* several candidates and nothing to add: list them */
	q_puts("\n");
	for (i = 0; i < n; i++)
		if (!strncmp(names[i], base, strlen(base)))
			q_printf("%s  ", names[i]);
	q_puts("\n");
	redraw(prompt);
}

/* returns false at end of input */
static bool read_line(char *out, size_t size)
{
	char prompt[160];
	unsigned long idle_ms = (unsigned long)hix_boot.screensaver_timeout * 1000;
	unsigned long snow_start;
	bool snow_arm = true;
	int width = prompt_text(prompt, sizeof(prompt));
	bool ok = true;

	se_begin(&edit, COLS - 1 - width);
	shell_snow_start();
	snow_start = (unsigned long)q_steelctl(STEEL_CTL_MSEC, 0, 0, 0);
	q_ioctl(0, TTY_SETTIMEOUT, 100);
	q_ioctl(0, TTY_SETRAW, 1);
	redraw(prompt);
	shell_snow_arm();
	snow_arm = false;
	for (;;) {
		int key = 0, act;
		long n = q_read(0, &key, sizeof(key));

		if (n == -ETIMEDOUT) {
			int status;
			long pid;

			shell_snow_tick();
			if (idle_ms &&
			    (unsigned long)q_steelctl(STEEL_CTL_MSEC, 0, 0, 0) -
			    snow_start >= idle_ms) {
				/* nobody typed for a while: hand the screen over */
				q_ioctl(0, TTY_SETTIMEOUT, 0);
				q_ioctl(0, TTY_SETRAW, 0);
				q_puts("\n");
				pid = q_spawn("screensaver");
				if (pid >= 0)
					q_wait4(pid, &status);
				q_ioctl(0, TTY_SETTIMEOUT, 100);
				q_ioctl(0, TTY_SETRAW, 1);
				shell_snow_start();
				snow_start = (unsigned long)
					q_steelctl(STEEL_CTL_MSEC, 0, 0, 0);
				snow_arm = true;
			}
			redraw(prompt);
			if (snow_arm) {
				shell_snow_arm();
				snow_arm = false;
			}
			continue;
		}
		if (n < (long)sizeof(key))
			continue;
		snow_start = (unsigned long)q_steelctl(STEEL_CTL_MSEC, 0, 0, 0);
		shell_snow_clear();
		act = se_key(&edit, key);
		if (act == SE_ENTER) {
			q_puts("\n");
			break;
		}
		if (act == SE_EOF) {
			q_puts("\n");
			ok = false;
			break;
		}
		if (act == SE_ABORT) {
			q_puts("^C\n");
			edit.buf[0] = '\0';
			break;
		}
		if (act == SE_CLEAR) {
			q_puts("\x1b[2J");
			shell_snow_arm();
		} else if (act == SE_TAB) {
			complete(prompt);
			shell_snow_arm();
		} else {
			redraw(prompt);
			shell_snow_arm();
		}
	}
	q_ioctl(0, TTY_SETRAW, 0);
	shell_snow_clear();
	strlcpy(out, edit.buf, size);
	return ok;
}

int sh_main(int argc, char **argv)
{
	static char line[SH_LINE_MAX];

	(void)argc;
	(void)argv;
	/*
	 * The state below is static and init starts a new shell after `exit`:
	 * a flag left over from the last one would make every new shell leave
	 * at once, and init would restart them forever.
	 */
	want_exit = false;
	se_init(&edit);
	sh_var_set(&vars, "PWD", cwd);
	sh_var_set(&vars, "HOSTNAME", "hix");
	sh_var_set(&vars, "?", "0");
	banner();

	while (!want_exit) {
		if (!read_line(line, sizeof(line)))
			break;
		se_history_add(&edit, line);
		run_line(line);
	}
	return 0;
}
