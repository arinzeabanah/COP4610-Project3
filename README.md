# FAT32 File System Utility

A shell-like program that mounts a FAT32 image and lets you inspect and modify it without corrupting it.

## Group Members (Group 9)
- Arinze Abanah
- Juan Medina Molina
- Robyn Wilson

## Division of Labor
- **Part 1 (Mount):** Arinze Abanah, Juan Medina Molina, Robyn Wilson
- **Part 2 (Navigation):** Arinze Abanah
- **Part 3 (Create):** Juan Medina Molina
- **Part 4 (Read):** Robyn Wilson
- **Part 5 (Update):** Arinze Abanah, Juan Medina Molina
- **Part 6 (Delete):** Robyn Wilson
- **Extra Credit:** TBD

## File Listing
```
filesys/
├── src/
│   ├── main.c        # prompt loop, command dispatch
│   ├── lexer.c       # input tokenizing
│   ├── fat32.c       # boot sector, FAT and cluster I/O
│   ├── dir.c         # directory entries and lookup
│   ├── cmd_mount.c   # info, exit
│   └── cmd_nav.c     # cd, ls
├── include/
│   ├── lexer.h
│   ├── fat32.h
│   ├── dir.h
│   └── commands.h
├── README.md
└── Makefile
```

## How to Compile & Execute
```bash
make                        # builds bin/filesys
./bin/filesys fat32.img     # or: make run IMG=fat32.img
make clean
```

## Bugs
- None known.

## Extra Credit
- TBD

## Considerations
- Names are matched case-insensitively against 8.3 short names; long-name and deleted entries are skipped.
- `cd ..` at the root stays at the root.
- The image is checked when mounted; invalid or truncated images are rejected.
- Broken directory cluster chains make `ls`/`cd` print an error instead of a partial listing.
