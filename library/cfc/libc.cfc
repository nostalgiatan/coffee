# Bundled C signatures for Coffee. Table key is libc or libm, not extract_library_name.
type FILE: object
c def exit(status: int) -> void:
c def puts(s: string) -> int(4)+:
c def malloc(size: int) -> object:
c def free(ptr: object) -> void:
c def printf(format: string, args: object) -> int(4)+:
c def fprintf(stream: object, format: string, args: object) -> int(4)+:
c def fputs(s: string, stream: object) -> int(4)+:
c def putchar(c: int) -> int(4)+:
c def fwrite(ptr: object, size: int, nmemb: int, stream: object) -> int(4)+:
c def strlen(s: string) -> int(4)+:
c def strcmp(s1: string, s2: string) -> int(4)+:
c def strncpy(dest: object, src: string, n: int) -> object:
c def strncmp(s1: string, s2: string, n: int) -> int(4)+:
c def strchr(s: string, c: int) -> object:
c def strstr(haystack: string, needle: string) -> object:
c def memcpy(dest: object, src: object, n: int) -> object:
c def memset(s: object, c: int, n: int) -> object:
c def memcmp(ptr1: object, ptr2: object, n: int) -> int(4)+:
c def abort() -> void:
c def atoi(nptr: string) -> int(4)+:
c def atof(nptr: string) -> float(8):
c def atol(nptr: string) -> int(4)+:
c def atoll(nptr: string) -> int(4)+:
c def getenv(name: string) -> object:
c def setenv(name: string, value: string, overwrite: int) -> int(4)+:
c def system(command: string) -> int(4)+:
c def rand() -> int(4)+:
c def srand(seed: int) -> void:
c def time(tloc: object) -> int(4)+:
c def perror(s: string) -> void:
c def strcat(dest: object, src: string) -> object:
c def strncat(dest: object, src: string, n: int) -> object:
c def strcpy(dest: object, src: string) -> object:
c def isalpha(c: int) -> int(4)+:
c def isdigit(c: int) -> int(4)+:
c def isalnum(c: int) -> int(4)+:
c def isspace(c: int) -> int(4)+:
c def islower(c: int) -> int(4)+:
c def isupper(c: int) -> int(4)+:
c def tolower(c: int) -> int(4)+:
c def toupper(c: int) -> int(4)+:
c def fopen(filename: string, mode: string) -> FILE:
c def fclose(stream: FILE) -> int(4)+:
c def fseek(stream: object, offset: int, whence: int) -> int(4)+:
c def ftell(stream: object) -> int(4)+:
c def rewind(stream: object) -> void:
c def fflush(stream: object) -> int(4)+:
c def feof(stream: object) -> int(4)+:
c def ferror(stream: object) -> int(4)+:
c def clearerr(stream: object) -> void:
c def remove(filename: string) -> int(4)+:
c def rename(oldname: string, newname: string) -> int(4)+:
c def tmpfile() -> object:
c def tmpnam(s: object) -> object:
c def setvbuf(stream: object, buf: object, mode: int, size: int) -> int(4)+:
c def setbuf(stream: object, buf: object) -> void:
c def getchar() -> int(4)+:
c def gets(s: object) -> int(4)+:
c def fgets(s: object, size: int, stream: object) -> object:
c def sin(x: float(8)) -> float(8):
c def cos(x: float(8)) -> float(8):
c def tan(x: float(8)) -> float(8):
c def asin(x: float(8)) -> float(8):
c def acos(x: float(8)) -> float(8):
c def atan(x: float(8)) -> float(8):
c def atan2(y: float(8), x: float(8)) -> float(8):
c def sinh(x: float(8)) -> float(8):
c def cosh(x: float(8)) -> float(8):
c def tanh(x: float(8)) -> float(8):
c def exp(x: float(8)) -> float(8):
c def log(x: float(8)) -> float(8):
c def log10(x: float(8)) -> float(8):
c def pow(x: float(8), y: float(8)) -> float(8):
c def sqrt(x: float(8)) -> float(8):
c def ceil(x: float(8)) -> float(8):
c def floor(x: float(8)) -> float(8):
c def fabs(x: float(8)) -> float(8):
c def fmod(x: float(8), y: float(8)) -> float(8):
c def calloc(nmemb: int, size: int) -> object:
c def realloc(ptr: object, size: int) -> object:
c def qsort(base: object, nmemb: int, size: int, compar: object) -> void:
c def bsearch(key: object, base: object, nmemb: int, size: int, compar: object) -> object:
c def abs(j: int) -> int(4)+:
c def labs(x: int) -> int(4)+:
c def llabs(x: int) -> int(4)+:
c def div(numer: int, denom: int) -> int(4)+:
c def ldiv(numer: int, denom: int) -> int(4)+:
c def lldiv(numer: int, denom: int) -> int(4)+:
c def sprintf(str: object, format: string, args: object) -> int(4)+:
c def snprintf(str: object, size: int, format: string, args: object) -> int(4)+:
c def sscanf(str: string, format: string, args: object) -> int(4)+:
c def fscanf(stream: object, format: string, args: object) -> int(4)+:
c def scanf(format: string, args: object) -> int(4)+:
c def strdup(s: string) -> object:
c def strndup(s: string, n: int) -> object:
c def strcasecmp(s1: string, s2: string) -> int(4)+:
c def strncasecmp(s1: string, s2: string, n: int) -> int(4)+:
c def strcoll(s1: string, s2: string) -> int(4)+:
c def strspn(s: string, accept: string) -> int(4)+:
c def strcspn(s: string, reject: string) -> int(4)+:
c def strpbrk(s: string, accept: string) -> object:
c def strrchr(s: string, c: int) -> object:
c def strxfrm(dest: object, src: string, n: int) -> int(4)+:
c def memchr(s: object, c: int, n: int) -> object:
c def memmove(dest: object, src: object, n: int) -> object:
c def memccpy(dest: object, src: object, c: int, n: int) -> object:
c def getpid() -> int(4)+:
c def getppid() -> int(4)+:
c def fork() -> int(4)+:
c def execv(path: string, argv: int) -> int(4)+:
c def execvp(file: string, argv: int) -> int(4)+:
c def execl(path: string, arg: string, args: object) -> int(4)+:
c def execlp(file: string, arg: string, args: object) -> int(4)+:
c def execle(path: string, arg: string, args: object) -> int(4)+:
c def execve(pathname: string, argv: int, envp: int) -> int(4)+:
c def _exit(status: int) -> void:
c def wait(status: object) -> int(4)+:
c def waitpid(pid: int, status: object, options: int) -> int(4)+:
c def pipe(pipefd: int) -> int(4)+:
c def dup(oldfd: int) -> int(4)+:
c def dup2(oldfd: int, newfd: int) -> int(4)+:
c def close(fd: int) -> int(4)+:
c def read(fd: int, buf: object, count: int) -> int(4)+:
c def write(fd: int, buf: object, count: int) -> int(4)+:
c def open(pathname: string, flags: int, args: object) -> int(4)+:
c def openat(dirfd: int, pathname: string, flags: int, args: object) -> int(4)+:
c def lseek(fd: int, offset: int, whence: int) -> int(4)+:
c def unlink(pathname: string) -> int(4)+:
c def rmdir(pathname: string) -> int(4)+:
c def mkdir(pathname: string, mode: int) -> int(4)+:
c def chdir(path: string) -> int(4)+:
c def getcwd(buf: object, size: int) -> object:
c def chmod(pathname: string, mode: int) -> int(4)+:
c def stat(pathname: string, statbuf: object) -> int(4)+:
c def lstat(pathname: string, statbuf: object) -> int(4)+:
c def fstat(fd: int, statbuf: object) -> int(4)+:
c def access(pathname: string, mode: int) -> int(4)+:
c def link(oldpath: string, newpath: string) -> int(4)+:
c def symlink(target: string, linkpath: string) -> int(4)+:
c def readlink(pathname: string, buf: object, bufsiz: int) -> int(4)+:
c def unlinkat(dirfd: int, pathname: string, flags: int) -> int(4)+:
c def usleep(usec: int) -> int(4)+:
c def clock_gettime(clk: int, ts: object) -> int(4)+:
c def sleep(seconds: int) -> int(4)+:
c def dlopen(filename: string, flags: int) -> object:
c def dlclose(handle: object) -> int(4)+:
c def dlsym(handle: object, symbol: string) -> object:
c def dlerror() -> object:
c def atexit(function: int) -> int(4)+:
c def isatty(fd: int) -> int(4)+:
c def fileno(stream: object) -> int(4)+:
c def fdopen(fd: int, mode: string) -> object:
c def fgetc(stream: object) -> int(4)+:
c def fputc(c: int, stream: object) -> int(4)+:
c def ungetc(c: int, stream: object) -> int(4)+:
c def fread(ptr: object, size: int, nmemb: int, stream: object) -> int(4)+:
c def fgetpos(stream: object, pos: object) -> int(4)+:
c def fsetpos(stream: object, pos: object) -> int(4)+:
