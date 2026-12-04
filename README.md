# FAT32 File System Utility

A shell-like program that mounts a FAT32 image and lets you inspect and modify it without
corrupting it.

## Group Members (Group 9)

* Arinze Abanah
* Juan Medina Molina
* Robyn Wilson

## Division of Labor

* Part 1 (Mount): Juan Medina Molina
* Part 2 (Navigation): Juan Medina Molina
* Part 3 (Create): Arinze Abanah
* Part 4 (Read): Arinze Abanah
* Part 5 (Update): Robyn Wilson
* Part 6 (Delete): Robyn Wilson
* Extra Credit: Arinze Abanah, Juan Medina Molina, Robyn Wilson

## File Listing

```
filesys/
├── src/
│   ├── main.c        # prompt loop, command dispatch
│   ├── lexer.c       # input tokenizing
│   ├── fat32.c       # boot sector, FAT and cluster I/O
│   ├── dir.c         # directory entries and lookup
│   ├── create.c      # new entries and cluster allocation
│   ├── openfile.c    # open-file table
│   ├── remove.c      # entry removal and cluster freeing
│   ├── cmd_mount.c   # info, exit
│   ├── cmd_nav.c     # cd, ls
│   ├── cmd_create.c  # mkdir, creat
│   ├── cmd_read.c    # open, close, lsof, lseek, read
│   ├── cmd_update.c  # write, mv
│   └── cmd_delete.c  # rm, rmdir
├── include/
│   ├── lexer.h
│   ├── fat32.h
│   ├── dir.h
│   ├── create.h
│   ├── openfile.h
│   ├── remove.h
│   └── commands.h
├── README.md
└── Makefile
```

## How to Compile & Execute

```
make                        # builds bin/filesys
./bin/filesys fat32.img     # or: make run IMG=fat32.img
make clean
```

## Bugs

* None known.

## Extra Credit

* TBD

## Considerations

* Names are matched case-insensitively against 8.3 short names; long-name and deleted entries
  are skipped.
* `cd ..` at the root stays at the root.
* The image is checked when mounted; invalid or truncated images are rejected.
* Broken directory cluster chains make `ls`/`cd` print an error instead of a partial listing.
* `mv` refuses a directory that contains an open file.
* `rm`, `rmdir` and `mv` also remove an entry's old long-name slots so none are left orphaned.
* `write` checks for enough free space before changing the image.
