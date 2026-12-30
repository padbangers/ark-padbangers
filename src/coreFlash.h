#ifndef core_flash_h
#define core_flash_h 1

// For headers that are also compiled on the computer (tests/host). CORE_FLASH is FLASHMEM for functions written inside a
// class: with FLASHMEM itself, the compiler mixes them with functions of other files and gives "section type conflict".
#ifdef FLASHMEM
#define CORE_FLASH __attribute__((section(".flashmem.core")))
#else
#define FLASHMEM
#define CORE_FLASH
#endif

#endif
