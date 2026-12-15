#define _GNU_SOURCE
#include <cairo.h>
#include <ctype.h>
#include <pango/pangocairo.h>
#include <pty.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

static const char *PALETTE_16[16] = {
    "#45475a", "#f38ba8", "#a6e3a1", "#f9e2af", "#89b4fa", "#f5c2e7",
    "#94e2d5", "#bac2de", "#585b70", "#f38ba8", "#a6e3a1", "#f9e2af",
    "#89b4fa", "#f5c2e7", "#94e2d5", "#a6adc8"};

static const char *BG_DEFAULT = "#1e1e2e";
static const char *FG_DEFAULT = "#cdd6f4";

typedef struct {
  char *data;
  size_t len;
  size_t cap;
} StrBuf;

static void sb_init(StrBuf *sb, size_t init_cap) {
  sb->cap = init_cap > 64 ? init_cap : 64;
  sb->len = 0;
  sb->data = malloc(sb->cap);
  if (!sb->data)
    exit(1);
  sb->data[0] = '\0';
}

static inline void sb_ensure(StrBuf *sb, size_t extra) {
  if (sb->len + extra + 1 >= sb->cap) {
    while (sb->len + extra + 1 >= sb->cap)
      sb->cap *= 2;
    sb->data = realloc(sb->data, sb->cap);
    if (!sb->data)
      exit(1);
  }
}

static inline void sb_append_raw(StrBuf *sb, const char *s, size_t n) {
  if (n == 0)
    return;
  sb_ensure(sb, n);
  memcpy(sb->data + sb->len, s, n);
  sb->len += n;
  sb->data[sb->len] = '\0';
}

static void sb_append_escaped(StrBuf *sb, const char *s, size_t n) {
  size_t start = 0;
  for (size_t i = 0; i < n; i++) {
    const char *rep = NULL;
    switch (s[i]) {
    case '&':
      rep = "&amp;";
      break;
    case '<':
      rep = "&lt;";
      break;
    case '>':
      rep = "&gt;";
      break;
    case '\r':
      rep = "";
      break;
    default:
      continue;
    }
    if (i > start)
      sb_append_raw(sb, s + start, i - start);
    if (*rep)
      sb_append_raw(sb, rep, strlen(rep));
    start = i + 1;
  }
  if (n > start)
    sb_append_raw(sb, s + start, n - start);
}

static void xterm256_to_hex(int idx, char out[8]) {
  if (idx < 0)
    idx = 0;
  if (idx > 255)
    idx = 255;
  if (idx < 16) {
    strcpy(out, PALETTE_16[idx]);
  } else if (idx < 232) {
    idx -= 16;
    static const int levels[6] = {0, 95, 135, 175, 215, 255};
    int r = levels[(idx / 36) % 6];
    int g = levels[(idx / 6) % 6];
    int b = levels[idx % 6];
    snprintf(out, 8, "#%02x%02x%02x", r, g, b);
  } else {
    int gray = 8 + (idx - 232) * 10;
    snprintf(out, 8, "#%02x%02x%02x", gray, gray, gray);
  }
}

static char *ansi_to_pango(const char *raw, size_t raw_len) {
  StrBuf out;
  sb_init(&out, raw_len * 2 + 256);

  char fg[16], bg[16];
  strcpy(fg, FG_DEFAULT);
  bg[0] = '\0';
  bool bold = false;
  bool span_open = false;

  const char *p = raw;
  const char *end = raw + raw_len;
  const char *text_start = p;

  while (p < end) {
    if (*p == '\x1b' && (p + 1 < end)) {
      if (p > text_start) {
        sb_append_escaped(&out, text_start, (size_t)(p - text_start));
      }
      if (*(p + 1) == '[') {
        p += 2;
        int params[32] = {0};
        int count = 0;
        while (p < end && !isalpha((unsigned char)*p)) {
          if (isdigit((unsigned char)*p)) {
            params[count++] = (int)strtol(p, (char **)&p, 10);
          } else {
            p++;
          }
          if (count >= 32)
            break;
        }
        char cmd = (p < end) ? *p++ : '\0';
        if (cmd == 'm') {
          if (count == 0) {
            strcpy(fg, FG_DEFAULT);
            bg[0] = '\0';
            bold = false;
          }
          for (int i = 0; i < count; i++) {
            int c = params[i];
            if (c == 0) {
              strcpy(fg, FG_DEFAULT);
              bg[0] = '\0';
              bold = false;
            } else if (c == 1) {
              bold = true;
            } else if (c == 22) {
              bold = false;
            } else if (c >= 30 && c <= 37) {
              strcpy(fg, PALETTE_16[c - 30]);
            } else if (c >= 90 && c <= 97) {
              strcpy(fg, PALETTE_16[c - 90 + 8]);
            } else if (c == 39) {
              strcpy(fg, FG_DEFAULT);
            } else if (c >= 40 && c <= 47) {
              strcpy(bg, PALETTE_16[c - 40]);
            } else if (c >= 100 && c <= 107) {
              strcpy(bg, PALETTE_16[c - 100 + 8]);
            } else if (c == 49) {
              bg[0] = '\0';
            } else if (c == 38 && i + 2 < count && params[i + 1] == 5) {
              xterm256_to_hex(params[i + 2], fg);
              i += 2;
            } else if (c == 38 && i + 4 < count && params[i + 1] == 2) {
              snprintf(fg, sizeof(fg), "#%02x%02x%02x", params[i + 2],
                       params[i + 3], params[i + 4]);
              i += 4;
            } else if (c == 48 && i + 2 < count && params[i + 1] == 5) {
              xterm256_to_hex(params[i + 2], bg);
              i += 2;
            } else if (c == 48 && i + 4 < count && params[i + 1] == 2) {
              snprintf(bg, sizeof(bg), "#%02x%02x%02x", params[i + 2],
                       params[i + 3], params[i + 4]);
              i += 4;
            }
          }
          if (span_open) {
            sb_append_raw(&out, "</span>", 7);
            span_open = false;
          }
          char tag[160];
          int tlen;
          if (bg[0] != '\0') {
            tlen = snprintf(
                tag, sizeof(tag),
                "<span foreground=\"%s\" background=\"%s\" weight=\"%s\">", fg,
                bg, bold ? "bold" : "normal");
          } else {
            tlen = snprintf(tag, sizeof(tag),
                            "<span foreground=\"%s\" weight=\"%s\">", fg,
                            bold ? "bold" : "normal");
          }
          sb_append_raw(&out, tag, (size_t)tlen);
          span_open = true;
        }
      } else if (*(p + 1) == ']') {
        p += 2;
        while (p < end && *p != '\a' &&
               !(*p == '\x1b' && p + 1 < end && *(p + 1) == '\\'))
          p++;
        if (p < end && *p == '\a')
          p++;
        else if (p + 1 < end && *p == '\x1b')
          p += 2;
      } else {
        p += 2;
      }
      text_start = p;
    } else {
      p++;
    }
  }
  if (p > text_start) {
    sb_append_escaped(&out, text_start, (size_t)(p - text_start));
  }
  if (span_open)
    sb_append_raw(&out, "</span>", 7);
  return out.data;
}

static void parse_hex(const char *hex, double *r, double *g, double *b) {
  unsigned int ri = 0, gi = 0, bi = 0;
  sscanf(hex + 1, "%02x%02x%02x", &ri, &gi, &bi);
  *r = ri / 255.0;
  *g = gi / 255.0;
  *b = bi / 255.0;
}

static void render_png(const char *markup, const char *out_path,
                       const char *font_desc) {
  cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
  cairo_t *cr = cairo_create(surf);

  PangoLayout *layout = pango_cairo_create_layout(cr);
  PangoFontDescription *desc = pango_font_description_from_string(font_desc);
  pango_layout_set_font_description(layout, desc);
  pango_layout_set_markup(layout, markup, -1);

  int text_w = 0, text_h = 0;
  pango_layout_get_pixel_size(layout, &text_w, &text_h);

  int pad = 20;
  int width = (text_w < 320 ? 320 : text_w) + pad * 2;
  int height = text_h + pad * 2;

  g_object_unref(layout);
  cairo_destroy(cr);
  cairo_surface_destroy(surf);

  surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
  cr = cairo_create(surf);

  double r, g, b;
  parse_hex(BG_DEFAULT, &r, &g, &b);
  cairo_set_source_rgb(cr, r, g, b);
  cairo_paint(cr);

  parse_hex(FG_DEFAULT, &r, &g, &b);
  cairo_set_source_rgb(cr, r, g, b);

  layout = pango_cairo_create_layout(cr);
  pango_layout_set_font_description(layout, desc);
  pango_layout_set_markup(layout, markup, -1);

  cairo_move_to(cr, pad, pad);
  pango_cairo_show_layout(cr, layout);
  cairo_surface_write_to_png(surf, out_path);

  pango_font_description_free(desc);
  g_object_unref(layout);
  cairo_destroy(cr);
  cairo_surface_destroy(surf);
}

static void print_shell_init(void) {
  static const char script[] =
      "_tsnap_post() {\n"
      "  local rc=$?\n"
      "  [ -z \"$TSNAP_DIR\" ] && return $rc\n"
      "  local hl=$(HISTTIMEFORMAT= history 1)\n"
      "  hl=\"${hl#\"${hl%%[![:space:]]*}\"}\"\n"
      "  local hn=\"${hl%%[[:space:]]*}\"\n"
      "  local cmd=\"${hl#*[[:space:]]}\"\n"
      "  cmd=\"${cmd#\"${cmd%%[![:space:]]*}\"}\"\n"
      "  if [ -n \"$hn\" ] && [ \"$hn\" != \"$_TSNAP_LAST_NUM\" ]; then\n"
      "    _TSNAP_LAST_NUM=\"$hn\"\n"
      "    case \"$cmd\" in igf|igf\\ *) return $rc ;; esac\n"
      "    mkdir -p \"$TSNAP_DIR\"\n"
      "    local out=$(printf \"%s/%03d.png\" \"$TSNAP_DIR\" \"$TSNAP_IDX\")\n"
      "    local "
      "prompt=$'\\e[1;32m'\"${USER}@${HOSTNAME}\"$'\\e[0m:'$'\\e[1;34m'\"${PWD/"
      "#$HOME/\\~}\"$'\\e[0m$ '\n"
      "    tsnap \"$out\" \"$prompt\" \"$cmd\" > /dev/null\n"
      "    echo -e \"\\e[90m[Đã chụp: $out]\\e[0m\"\n"
      "    TSNAP_IDX=$((TSNAP_IDX + 1))\n"
      "  fi\n"
      "  return $rc\n"
      "}\n"
      "PROMPT_COMMAND=\"_tsnap_post${PROMPT_COMMAND:+; $PROMPT_COMMAND}\"\n"
      "igf() {\n"
      "  case \"$1\" in\n"
      "    on)\n"
      "      local t=\"${2:-./shots}\"\n"
      "      mkdir -p \"$t\"\n"
      "      export TSNAP_DIR=\"$(cd \"$t\" && pwd)\"\n"
      "      export TSNAP_IDX=1\n"
      "      local h=$(HISTTIMEFORMAT= history 1)\n"
      "      h=\"${h#\"${h%%[![:space:]]*}\"}\"\n"
      "      export _TSNAP_LAST_NUM=\"${h%%[[:space:]]*}\"\n"
      "      echo \"Bắt đầu chụp tự động vào: $TSNAP_DIR (gõ 'igf off' để "
      "dừng)\"\n"
      "      ;;\n"
      "    off)\n"
      "      unset TSNAP_DIR TSNAP_IDX _TSNAP_LAST_NUM\n"
      "      echo \"Đã tắt chế độ chụp tự động.\"\n"
      "      ;;\n"
      "    \"\")\n"
      "      echo \"Cách dùng: igf <lệnh> | igf on [thư_mục] | igf off\"\n"
      "      ;;\n"
      "    *)\n"
      "      local d=\"${TSNAP_DIR:-./shots}\"\n"
      "      mkdir -p \"$d\"\n"
      "      local out=\"$d/$(date +%Y%m%d_%H%M%S).png\"\n"
      "      local "
      "prompt=$'\\e[1;32m'\"${USER}@${HOSTNAME}\"$'\\e[0m:'$'\\e[1;34m'\"${PWD/"
      "#$HOME/\\~}\"$'\\e[0m$ '\n"
      "      tsnap \"$out\" \"$prompt\" \"$*\"\n"
      "      echo -e \"\\e[90m[Đã lưu ảnh: $out]\\e[0m\"\n"
      "      ;;\n"
      "  esac\n"
      "}\n";

  fputs(script, stdout);
}

int main(int argc, char *argv[]) {
  if (argc == 2 && strcmp(argv[1], "--init") == 0) {
    print_shell_init();
    return 0;
  }

  if (argc < 4) {
    fprintf(stderr,
            "Cách dùng:\n  %s <out.png> <prompt> <command>\n  eval \"$(%s "
            "--init)\"\n",
            argv[0], argv[0]);
    return 1;
  }

  const char *out_png = argv[1];
  const char *prompt_str = argv[2];
  const char *cmd = argv[3];

  struct winsize ws = {.ws_row = 40, .ws_col = 120};
  ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws);

  int master_fd;
  pid_t pid = forkpty(&master_fd, NULL, NULL, &ws);
  if (pid < 0) {
    perror("forkpty");
    return 1;
  }

  if (pid == 0) {
    setenv("TERM", "xterm-256color", 1);
    execlp("bash", "bash", "-c", cmd, (char *)NULL);
    _exit(127);
  }

  StrBuf raw;
  sb_init(&raw, 16384);
  sb_append_raw(&raw, prompt_str, strlen(prompt_str));
  sb_append_raw(&raw, cmd, strlen(cmd));
  sb_append_raw(&raw, "\n", 1);

  char buf[8192];
  ssize_t n;
  while ((n = read(master_fd, buf, sizeof(buf))) > 0) {
    (void)write(STDOUT_FILENO, buf, (size_t)n);
    sb_append_raw(&raw, buf, (size_t)n);
  }
  close(master_fd);

  int status = 0;
  waitpid(pid, &status, 0);

  while (raw.len > 0 &&
         (raw.data[raw.len - 1] == '\n' || raw.data[raw.len - 1] == '\r')) {
    raw.data[--raw.len] = '\0';
  }

  char *markup = ansi_to_pango(raw.data, raw.len);
  render_png(markup, out_png, "JetBrains Mono 13");

  free(markup);
  free(raw.data);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
