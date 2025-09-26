#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "defs.h"

// ASCII Art for "CHOI"
const char* choi_art[] = {
"                                    .MMM.                                                                        .,;cloooolc:'.        \n",
"                KMMMMMMMMMX         xMMd                    xKKKKKKKKKKMMMXKKKKKKKKKK:                      .:kXMMWXK00O00KNMMMWO:     \n",
"                ..........         .MMW                               cMMM                                .OMMOc'.           .cXMMK    \n",
"           ,,,,,,,,,,,,,,,,,,,     kMMo                             .xMMMM:                              :MMX.                  MMM,   \n",
"          oWWWWWWWMMMWWWWWWWWd    .MMW                           .c0MNl.KMMk'                            MMM.                  ,MMN    \n",
"                 ;MMM,            OMMl                      .;oONMXd,    :KMMNkc.                       .MMMd                .oMMK.    \n",
"               .dMWMM0           'MMN                   dOXMMW0d;.         .lOWMMMKk.                    ,XMMNkl:,'....';:okXMWk,      \n",
"             ,kMWd oMMNl         0MMl                   Odc,.                  .;oOc                       .cx0XWMMMMMMWNKOdc'         \n",
"         .ckWM0c    'OMMMOc.    ,MMW                                                                                                   \n",
"      ,kNMWOc. .,,'   .l0MMO    KMMc                0MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM.                                                 \n",
"      .0l'     OMMl      .,    ;MMN                               xMMK                            xMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM;   \n",
"              .MMW             XMM:                               WMM,                                          oMMN                   \n",
"              OMMl    ...,;:  ;MMX                    .MMW.      oMM0                                           KMMc                   \n",
"   ;KKKKKKKXXXMMMWWWMMMMMWNk  XMM;                    OMMo       xxx.                                          ;MMN                    \n",
"   ,:::::::::::;;,,'...      ;MMK                    .MMW                                                      XMMc                    \n",
"                             XMM,                    OMM0                                                     cMMX                     \n",
"                            :MMK                    .NNNNNNNNNNNNNNNNNNNNNNNN0                                NMM:                     \n",
"                            .''.                                                                              ...                      \n",
};

const int art_height = 18;

// Simple delay function for kernel use
void kernel_delay(int cycles) {
  for(volatile int i = 0; i < cycles * 1000000; i++)
    ;
}

// Rainbow color effect for kernel
void print_name(void) {
  // ANSI color codes for rainbow effect
  const char* colors[] = {
    "\033[31m", // Red
    "\033[33m", // Yellow  
    "\033[32m", // Green
    "\033[36m", // Cyan
    "\033[34m", // Blue
    "\033[35m", // Magenta
    "\033[91m", // Bright Red
    "\033[93m", // Bright Yellow
    "\033[92m", // Bright Green
    "\033[96m", // Bright Cyan
    "\033[94m", // Bright Blue
    "\033[95m"  // Bright Magenta
  };
  const char* reset = "\033[0m"; // Reset color
  
  // Print the ASCII art with rainbow colors
  for(int i = 0; i < art_height; i++) {
    // Use different color for each line, cycling through the rainbow
    int color_index = i % 12;
    printf("    %s%s%s\n", colors[color_index], choi_art[i], reset);
  }
}

volatile static int started = 0;

// start() jumps here in supervisor mode on all CPUs.
void
main()
{
  if(cpuid() == 0){
    consoleinit();
    printfinit();
    printf("\n");
    printf("xv6 kernel is booting\n");
    printf("\n");
    
    printf("SNUOS2025\n");
    printf("2020-17316\n");
    print_name();
    printf("\n");

    kinit();         // physical page allocator
    kvminit();       // create kernel page table
    kvminithart();   // turn on paging
    procinit();      // process table
    trapinit();      // trap vectors
    trapinithart();  // install kernel trap vector
    plicinit();      // set up interrupt controller
    plicinithart();  // ask PLIC for device interrupts
    binit();         // buffer cache
    iinit();         // inode table
    fileinit();      // file table
    virtio_disk_init(); // emulated hard disk
    userinit();      // first user process
    __sync_synchronize();
    started = 1;
  } else {
    while(started == 0)
      ;
    __sync_synchronize();
    printf("hart %d starting\n", cpuid());
    kvminithart();    // turn on paging
    trapinithart();   // install kernel trap vector
    plicinithart();   // ask PLIC for device interrupts
  }

  scheduler();        
}
