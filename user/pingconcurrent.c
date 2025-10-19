#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// Test concurrent pings from multiple processes to the same hart
void
test_concurrent_pings(char *s)
{
  printf("%s: testing concurrent pings from multiple processes\n", s);
  
  int num_processes = 3;
  int pings_per_process = 100;
  int target_hart = 1;
  
  // Get initial count
  int initial_count = pong(target_hart);
  
  // Create multiple child processes
  for (int i = 0; i < num_processes; i++) {
    int pid = fork();
    if (pid < 0) {
      printf("%s: fork failed\n", s);
      exit(1);
    }
    
    if (pid == 0) {
      // Child process: send pings
      for (int j = 0; j < pings_per_process; j++) {
        if (ping(target_hart) < 0) {
          printf("%s: child %d ping %d failed\n", s, i, j);
          exit(1);
        }
        // pause(1); // Small delay
      }
      exit(0);
    }
  }
  
  // Parent: wait for all children
  for (int i = 0; i < num_processes; i++) {
    wait(0);
  }
  
  // Allow time for all interrupts to be processed
  pause(50);
  
  // Check the count increased by expected amount
  int expected_increase = num_processes * pings_per_process;
  int actual_count = pong(target_hart);
  
  if (actual_count != initial_count + expected_increase) {
    printf("%s: concurrent ping test failed - expected count %d, got %d\n", 
           s, initial_count + expected_increase, actual_count);
    exit(1);
  }
  
  printf("%s: concurrent ping test passed (%d new pings)\n", s, expected_increase);
}

int
main(int argc, char *argv[])
{
  if (argc != 1) {
    fprintf(2, "usage: pingconcurrent\n");
    exit(1);
  }
  
  printf("Starting concurrent ping test suite...\n");
  
  test_concurrent_pings("pingconcurrent");
  
  printf("All concurrent ping tests completed successfully!\n");
  exit(0);
}
