#include <stdio.h>
#include <string.h>
#include "share_pack.h"

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "pack")) return !share_pack(argv[2], argv[3]);
    if (argc != 3 || strcmp(argv[1], "check")) return 2;
    SongInfo info = {0};
    if (!share_unpack(argv[2], "checked", &info)) return 1;
    share_cleanup("checked");
    printf("%d\t%s\n", info.bpm, info.name);
    return 0;
}
