#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

// Test 1: Basic single ping test
void
test_basic_ping(char *s)
{
  printf("%s: testing basic ping functionality\n", s);
  
  // Get initial count
  int initial_count = pong(1);
  
  // Ping hart 1 from hart 0 (if we have multiple harts)
  if (ping(1) < 0) {
    printf("%s: basic ping to hart 1 failed\n", s);
    exit(1);
  }
  
  // Small delay to allow interrupt processing
  pause(10);
  
  // Check the count increased by 1
  int new_count = pong(1);
  if (new_count != initial_count + 1) {
    printf("%s: expected count %d, got %d\n", s, initial_count + 1, new_count);
    exit(1);
  }
  
  printf("%s: basic ping test passed\n", s);
}

// Test 2: Multiple pings to same hart
void
test_multiple_pings(char *s)
{
  printf("%s: testing multiple pings to same hart\n", s);
  
  // Get initial count
  int initial_count = pong(1);
  int num_pings = 5;
  
  // Send multiple pings to hart 1
  for (int i = 0; i < num_pings; i++) {
    if (ping(1) < 0) {
      printf("%s: ping %d to hart 1 failed\n", s, i);
      exit(1);
    }
    pause(1); // Small delay between pings
  }
  
  // Allow time for all interrupts to be processed
  pause(20);
  
  // Check the count increased by num_pings
  int new_count = pong(1);
  if (new_count != initial_count + num_pings) {
    printf("%s: expected count %d, got %d\n", s, initial_count + num_pings, new_count);
    exit(1);
  }
  
  printf("%s: multiple pings test passed\n", s);
}

// Test 3: Self-ping test
void
test_self_ping(char *s)
{
  printf("%s: testing self-ping functionality\n", s);
  
  // Get initial count for hart 0
  int initial_count = pong(0);
  
  // Ping ourselves
  if (ping(0) < 0) {
    printf("%s: self-ping failed\n", s);
    exit(1);
  }
  
  pause(10);
  
  // Check the count increased by 1
  int new_count = pong(0);
  if (new_count != initial_count + 1) {
    printf("%s: expected count %d for self-ping, got %d\n", s, initial_count + 1, new_count);
    exit(1);
  }
  
  printf("%s: self-ping test passed\n", s);
}

// Test 4: Invalid hart test
void
test_invalid_hart(char *s)
{
  printf("%s: testing invalid hart handling\n", s);
  
  // Try to ping a non-existent hart (assuming max 4 harts)
  if (ping(99) >= 0) {
    printf("%s: ping to invalid hart should have failed\n", s);
    exit(1);
  }
  
  if (ping(-1) >= 0) {
    printf("%s: ping to negative hart should have failed\n", s);
    exit(1);
  }
  
  printf("%s: invalid hart test passed\n", s);
}

// Test 5: Ping to different harts
void
test_ping_different_harts(char *s)
{
  printf("%s: testing ping to different harts\n", s);
  
  // Ping different harts if they exist
  int harts_to_test[] = {1, 2, 3};
  int num_harts = 3;
  
  for (int i = 0; i < num_harts; i++) {
    int hart = harts_to_test[i];
    if (ping(hart) < 0) {
      // Hart might not exist, that's ok for this test
      printf("%s: ping to hart %d failed (hart may not exist)\n", s, hart);
      continue;
    }
    pause(5);
  }
  
  // Check counts for each hart
  for (int i = 0; i < num_harts; i++) {
    int hart = harts_to_test[i];
    int count = pong(hart);
    if (count > 0) {
      printf("%s: hart %d received %d pings\n", s, hart, count);
    }
  }
  
  printf("%s: ping to different harts test completed\n", s);
}

// Test 6: Rapid ping test (stress test)
void
test_rapid_pings(char *s)
{
  printf("%s: testing rapid ping sequence\n", s);
  
  // Get initial count
  int initial_count = pong(1);
  int num_pings = 10;
  
  // Send rapid pings without delays
  for (int i = 0; i < num_pings; i++) {
    if (ping(1) < 0) {
      printf("%s: rapid ping %d failed\n", s, i);
      exit(1);
    }
  }
  
  // Allow time for processing
  pause(50);
  
  // Check the count increased by num_pings
  int new_count = pong(1);
  if (new_count != initial_count + num_pings) {
    printf("%s: rapid ping test failed - expected %d, got %d\n", s, initial_count + num_pings, new_count);
    exit(1);
  }
  
  printf("%s: rapid ping test passed\n", s);
}

// Test runner function
void
run_ping_tests(char *s)
{
  printf("Starting ping test suite...\n");
  
  // Run all tests
  test_basic_ping(s);
  test_multiple_pings(s);
  test_self_ping(s);
  test_invalid_hart(s);
  test_ping_different_harts(s);
  test_rapid_pings(s);
  
  printf("All ping tests completed successfully!\n");
}

int
main(int argc, char *argv[])
{
  if (argc != 1) {
    fprintf(2, "usage: pingtest\n");
    exit(1);
  }
  
  run_ping_tests("pingtest");
  exit(0);
}
