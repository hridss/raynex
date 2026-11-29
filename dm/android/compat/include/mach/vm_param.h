// Android port: Mach's page-size constants
#pragma once
#include <unistd.h>
#define vm_page_size 0   /* the host asks vm_page_size through a variable on Darwin; platforms use getpagesize() */
