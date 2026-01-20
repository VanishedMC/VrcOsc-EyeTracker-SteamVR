#include "pch.h"
#include "shared_memory.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#endif

SharedState* map_shared_memory() {
#ifdef _WIN32
    HANDLE hMap = CreateFileMappingA(
        INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(SharedState), "Local\\BabbleGaze");

    return (SharedState*)MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedState));
#else
    int fd = shm_open("/BabbleGaze", O_RDWR, 0666);
    return (SharedState*)mmap(nullptr, sizeof(SharedState), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
#endif
}
