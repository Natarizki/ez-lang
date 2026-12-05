#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *read_all(const char *path, size_t *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    fprintf(stderr, "embed: cannot open %s\n", path);
    exit(1);
  }
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    exit(1);
  }
  long n = ftell(f);
  if (n < 0) {
    fclose(f);
    exit(1);
  }
  rewind(f);
  unsigned char *buf = (unsigned char *)malloc((size_t)n + 1);
  if (!buf) {
    fclose(f);
    exit(1);
  }
  if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
    fclose(f);
    exit(1);
  }
  fclose(f);
  buf[n] = 0;
  *out_len = (size_t)n;
  return buf;
}

static void emit(const char *name, const unsigned char *data, size_t n) {
  printf("static const char %s[] = {\n", name);
  for (size_t i = 0; i < n; i++) {
    if (i % 16 == 0) printf("  ");
    printf("0x%02x,", data[i]);
    if (i % 16 == 15) printf("\n");
    else printf(" ");
  }
  if (n % 16 != 0) printf("\n");
  printf("  0x00\n};\n\n");
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: embed <ezrt.h> <ezrt.c>\n");
    return 1;
  }
  size_t hn = 0, cn = 0;
  unsigned char *h = read_all(argv[1], &hn);
  unsigned char *c = read_all(argv[2], &cn);

  printf("#ifndef EZ_EMBEDDED_H\n#define EZ_EMBEDDED_H\n\n");
  emit("ez_embedded_h", h, hn);
  emit("ez_embedded_c", c, cn);
  printf("#endif\n");

  free(h);
  free(c);
  return 0;
}
