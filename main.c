// NOTE 1: I prefer not to decompose code into many separate functions if there is no
//  very strong reason to do so, i.e. if some part of code repeated multiple times
//  or is of very large size or high complexity.
//  If I were to work in an existing codebase - I would definitely use existing routines
//  so that the code would look something like:
//
//  int main() {
//      ...
//      ParseArgs(...);
//      ReadFile(...);
//      ASCIIToHex(...) or HexToASCII(...)
//      ...
//  }
//
//  but in this particular case (standalone program) I see no point in separating code like above.
//  Again: I am NOT against functions and decomposition if there is a strong reason for such.

// NOTE 2: I assume that input .hex file contains valid 2-digit data in one line, no newline at the end.

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CONV_ERROR_NONE                     0
#define CONV_ERROR_ARG_INVALID              1
#define CONV_ERROR_FILE_OPEN_FAILURE        2
#define CONV_ERROR_FILE_INVALID_CONTENTS    3
#define CONV_ERROR_FILE_WRITE_FAILURE       4
#define CONV_ERROR_MALLOC_FAILURE           5

#define CONV_MODE_ASCII_TO_BIN  0
#define CONV_MODE_BIN_TO_ASCII  1

char *HelpMessage =
    "Usage: conv.exe [-a FILE | -b FILE | -h].\n"
    "Convert ASCII HEX file to binary or vice versa and save it to file.\n\n"
    "Options:\n"
    "\t-a\tconvert input ASCII HEX file to binary and save to <filename>.bin\n"
    "\t-b\tconvert input binary file to ASCII HEX and save to <filename>.hex\n"
    "\t-h\tprint this help message";

FILE *InFilePtr   = NULL;
FILE *OutFilePtr  = NULL;
char *NewFilename = NULL;

void CleanUp(void) {
    if (InFilePtr) {
        if (fclose(InFilePtr) == EOF) {
            fprintf(stderr, "Failure closing input file. errno = %d\n", errno);
        }
    }
    if (OutFilePtr) {
        if (fclose(OutFilePtr) == EOF) {
            fprintf(stderr, "Failure closing resulting file. errno = %d\n", errno);
        }
    }

    // I would prefer not to call free() in this case as Linux and Windows will free the memory on program exit,
    // but I still call it because of static analyzers getting mad at me. And so that you know that I am aware
    // of proper memory handling.
    free(NewFilename);
}

int main(int argc, char **argv) {
    atexit(CleanUp);

    if (argc < 2) {
        fprintf(stderr, "%s\n", HelpMessage);
        exit(CONV_ERROR_ARG_INVALID);
    }

    char *Filename = NULL;
    int Mode = -1;

    int Option;
    while ((Option = getopt(argc, argv, "ha:b:")) != -1) {
        switch (Option) {
        case 'h': {
            fprintf(stdout, "%s\n", HelpMessage);
            exit(CONV_ERROR_NONE);
        }
        case 'a': {
            Mode = CONV_MODE_ASCII_TO_BIN;
            Filename = optarg;
        } break;
        case 'b': {
            Mode = CONV_MODE_BIN_TO_ASCII;
            Filename = optarg;
        } break;
        default: { // '?' char (undefined flag or missing argument for '-a' or '-b')
            fprintf(stderr, "%s\n", HelpMessage);
            exit(CONV_ERROR_ARG_INVALID);
        }
        }
    }

    if (Filename == NULL) {
        fprintf(stdout, "%s\n", HelpMessage);
        exit(CONV_ERROR_ARG_INVALID);
    }

    InFilePtr = fopen(Filename, "rb");
    if (InFilePtr == NULL) {
        fprintf(stderr, "Failed to open file %s for reading. errno = %d\n", Filename, errno);
        exit(CONV_ERROR_FILE_OPEN_FAILURE);
    }

    const char *Basename = strrchr(Filename, '/');
    if (Basename == NULL) {
        Basename = strrchr(Filename, '\\'); // For Windows-style path
        if (Basename == NULL) {
            Basename = Filename;
        }
    }
    else {
        Basename += 1;
    }
    size_t NewFilenameLength = strlen(Basename) + 5; // For .hex or .bin
    NewFilename = malloc(NewFilenameLength);
    if (NewFilename == NULL) {
        fprintf(stderr, "Failed to allocate memory for new filename.\n");
        exit(CONV_ERROR_MALLOC_FAILURE);
    }
    if (Mode == CONV_MODE_ASCII_TO_BIN) {
        snprintf(NewFilename, NewFilenameLength, "%s.bin", Basename);
    } else {
        snprintf(NewFilename, NewFilenameLength, "%s.hex", Basename);
    }
    OutFilePtr = fopen(NewFilename, "wb");
    if (OutFilePtr == NULL) {
        fprintf(stderr, "Failed to create file %s for writing. errno = %d\n", NewFilename, errno);
        exit(CONV_ERROR_FILE_OPEN_FAILURE);
    }

    if (Mode == CONV_MODE_ASCII_TO_BIN) {
        char HEXByte[2];
        size_t BytesRead = 0;
        while ((BytesRead = fread(HEXByte, 1, 2, InFilePtr)) == 2) {
            for (int i = 0; i < 2; ++i) {
                if (HEXByte[i] >= '0' && HEXByte[i] <= '9') {
                    HEXByte[i] -= '0';
                }
                else if (HEXByte[i] >= 'a' && HEXByte[i] <= 'f') {
                    HEXByte[i] = (char)(HEXByte[i] - 'a' + (char)10);
                }
                else if (HEXByte[i] >= 'A' && HEXByte[i] <= 'F') {
                    HEXByte[i] = (char)(HEXByte[i] - 'A' + 10);
                }
                else {
                    fprintf(stderr, "File contains invalid character: < %c > or is of invalid structure. Only [0-9][a-f][A-F] characters allowed and no newlines.\n", HEXByte[i]);
                    exit(CONV_ERROR_FILE_INVALID_CONTENTS);
                }
            }

            const uint8_t CurrentByte = (HEXByte[1]) | ((uint8_t)HEXByte[0] << 4);
            if (fputc(CurrentByte, OutFilePtr) == EOF) {
                fprintf(stderr, "Failed to write to file. errno = %d\n", errno);
                exit(CONV_ERROR_FILE_WRITE_FAILURE);
            }
        }
        if (BytesRead != 0) {
            fprintf(stderr, "File %s contains unprocessed character < %c > at the end.", Filename, HEXByte[0]);
            exit(CONV_ERROR_FILE_INVALID_CONTENTS);
        }
    }
    else { // CONV_MODE_BIN_TO_ASCII
        int c;
        while ((c = fgetc(InFilePtr)) != EOF) {
            const char Digits[] = "0123456789ABCDEF";

            uint8_t HEXByte[2];

            HEXByte[0] = (uint8_t)( ((uint8_t)c & (uint8_t)0xF0) >> 4 );
            HEXByte[1] = (uint8_t)( (uint8_t)c & (uint8_t)0x0F );

            HEXByte[0] = Digits[HEXByte[0]];
            HEXByte[1] = Digits[HEXByte[1]];

            if (fwrite(HEXByte, 1, 2, OutFilePtr) != 2) {
                if (ferror(OutFilePtr)) {
                    fprintf(stderr, "Failed to write to file. errno = %d\n", errno);
                    exit(CONV_ERROR_FILE_WRITE_FAILURE);
                }
            }
        }
        if (ferror(InFilePtr)) {
            fprintf(stderr, "Failed to read input file. errno = %d\n", errno);
            exit(CONV_ERROR_FILE_INVALID_CONTENTS);
        }
    }

    exit(CONV_ERROR_NONE);
}