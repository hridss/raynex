// Android port: everything is in mach/mach.h
#pragma once
#include <mach/mach.h>

#define VM_INHERIT_SHARE 1
#define VM_INHERIT_COPY 2
#define VM_INHERIT_NONE 3
int mach_vm_protect(int task, uint64_t addr, uint64_t size, int set_max, vm_prot_t prot);
int mach_vm_deallocate(int task, uint64_t addr, uint64_t size);
