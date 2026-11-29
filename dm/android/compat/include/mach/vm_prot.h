// Android port: Mach's memory-protection bits (code_write.h, plat code), mapped onto their mprotect equivalents by the compat implementation.
#pragma once
typedef int vm_prot_t;
#define VM_PROT_NONE 0x0
#define VM_PROT_READ 0x1
#define VM_PROT_WRITE 0x2
#define VM_PROT_EXECUTE 0x4
#define VM_PROT_DEFAULT (VM_PROT_READ | VM_PROT_WRITE)
#define VM_PROT_ALL (VM_PROT_READ | VM_PROT_WRITE | VM_PROT_EXECUTE)
