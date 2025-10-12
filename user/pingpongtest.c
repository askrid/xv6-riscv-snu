#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

#define PASS "\033[32mPASS\033[0m"
#define FAIL "\033[31mFAIL\033[0m"

int test_num = 0;

void
test_start(char *name)
{
  test_num++;
  printf("Test %d: %s ... ", test_num, name);
}

void
test_pass(void)
{
  printf("%s\n", PASS);
}

void
test_fail(char *msg)
{
  printf("%s: %s\n", FAIL, msg);
  exit(1);
}

void
test_basic_ping_pong(void)
{
  test_start("Basic ping and pong");
  
  uint64 before = pong(0);
  ping(0);
  pause(10);  // Give time for interrupt to be handled
  uint64 after = pong(0);
  
  if (after == before + 1) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld\n", before + 1, after);
    test_fail("counter mismatch");
  }
}

void
test_multiple_pings(void)
{
  test_start("Multiple pings to same hart");
  
  uint64 before = pong(1);
  int count = 10;
  
  for (int i = 0; i < count; i++) {
    ping(1);
  }
  
  pause(100);  // Give time for all interrupts
  uint64 after = pong(1);
  
  if (after == before + count) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld\n", before + count, after);
    test_fail("counter mismatch");
  }
}

void
test_rapid_pings(void)
{
  test_start("Rapid successive pings (no sleep)");
  
  uint64 before = pong(0);
  int count = 100;
  
  for (int i = 0; i < count; i++) {
    ping(0);
  }
  
  pause(200);  // Give time for all interrupts
  uint64 after = pong(0);
  
  if (after == before + count) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld\n", before + count, after);
    test_fail("counter mismatch");
  }
}

void
test_self_ping(void)
{
  test_start("Self-ping (hart pings itself)");
  
  int hart = 0;  // Assuming we're on hart 0
  uint64 before = pong(hart);
  
  ping(hart);
  pause(10);
  
  uint64 after = pong(hart);
  
  if (after == before + 1) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld\n", before + 1, after);
    test_fail("self-ping failed");
  }
}

void
test_invalid_hart_negative(void)
{
  test_start("Invalid hart number (negative)");
  
  int ret = ping(-1);
  
  if (ret == -1) {
    test_pass();
  } else {
    test_fail("should return -1");
  }
}

void
test_invalid_hart_large(void)
{
  test_start("Invalid hart number (too large)");
  
  int ret = ping(100);
  
  if (ret == -1) {
    test_pass();
  } else {
    test_fail("should return -1");
  }
}

void
test_pong_invalid_hart(void)
{
  test_start("Pong with invalid hart");
  
  uint64 ret = pong(-1);
  
  if (ret == -1) {
    test_pass();
  } else {
    test_fail("should return -1");
  }
}

void
test_interleaved_ping_pong(void)
{
  test_start("Interleaved ping and pong");
  
  uint64 count0 = pong(0);
  ping(0);
  pause(10);
  uint64 count1 = pong(0);
  ping(0);
  pause(10);
  uint64 count2 = pong(0);
  ping(0);
  pause(10);
  uint64 count3 = pong(0);
  
  if (count1 == count0 + 1 && count2 == count1 + 1 && count3 == count2 + 1) {
    test_pass();
  } else {
    printf("Counts: %ld -> %ld -> %ld -> %ld\n", count0, count1, count2, count3);
    test_fail("unexpected counter progression");
  }
}

void
test_ping_all_harts(void)
{
  test_start("Ping all available harts");
  
  // Assume we have at least 2 harts
  for (int hart = 0; hart < 2; hart++) {
    uint64 before = pong(hart);
    ping(hart);
    pause(10);
    uint64 after = pong(hart);
    
    if (after != before + 1) {
      printf("Hart %d: expected %ld, got %ld\n", hart, before + 1, after);
      test_fail("counter mismatch");
      return;
    }
  }
  
  test_pass();
}

void
test_concurrent_pings_different_harts(void)
{
  test_start("Concurrent pings to different harts");
  
  uint64 before0 = pong(0);
  uint64 before1 = pong(1);
  
  // Ping both harts without waiting
  ping(0);
  ping(1);
  ping(0);
  ping(1);
  
  pause(50);
  
  uint64 after0 = pong(0);
  uint64 after1 = pong(1);
  
  if (after0 == before0 + 2 && after1 == before1 + 2) {
    test_pass();
  } else {
    printf("Hart 0: %ld -> %ld, Hart 1: %ld -> %ld\n", 
           before0, after0, before1, after1);
    test_fail("counter mismatch");
  }
}

void
test_many_pings_single_hart(void)
{
  test_start("Stress test: 1000 pings to single hart");
  
  int hart = 0;
  uint64 before = pong(hart);
  int count = 1000;
  
  for (int i = 0; i < count; i++) {
    ping(hart);
  }
  
  pause(1000);  // Give plenty of time
  uint64 after = pong(hart);
  
  if (after == before + count) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld (lost %ld IPIs)\n", 
           before + count, after, count - (after - before));
    test_fail("lost IPIs");
  }
}

void
test_fork_ping(void)
{
  test_start("Ping from child process");
  
  uint64 before = pong(0);
  
  int pid = fork();
  if (pid == 0) {
    // Child
    ping(0);
    exit(0);
  } else {
    // Parent
    wait(0);
    pause(10);
    uint64 after = pong(0);
    
    if (after == before + 1) {
      test_pass();
    } else {
      printf("Expected %ld, got %ld\n", before + 1, after);
      test_fail("fork ping failed");
    }
  }
}

void
test_concurrent_ping_same_target(void)
{
  test_start("Concurrent pings from multiple harts to same target");
  
  int target = 0;
  uint64 before = pong(target);
  int num_procs = 4;
  int pings_per_proc = 20;
  
  // Fork multiple processes that will run on different harts
  for (int i = 0; i < num_procs; i++) {
    int pid = fork();
    if (pid == 0) {
      // Child - send pings rapidly
      for (int j = 0; j < pings_per_proc; j++) {
        ping(target);
      }
      exit(0);
    }
  }
  
  // Wait for all children
  for (int i = 0; i < num_procs; i++) {
    wait(0);
  }
  
  pause(1000);  // Give time for all interrupts
  uint64 after = pong(target);
  uint64 expected = before + (num_procs * pings_per_proc);
  
  if (after == expected) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld (lost %ld IPIs)\n", 
           expected, after, expected - after);
    test_fail("lost IPIs with concurrent senders");
  }
}

void
test_atomic_pending_increment(void)
{
  test_start("Atomic pending increment (race condition test)");
  
  // This test stresses the atomic operations on pending counter
  int target = 1;
  uint64 before = pong(target);
  int num_procs = 8;  // Maximize concurrent senders
  int pings_per_proc = 50;
  
  for (int i = 0; i < num_procs; i++) {
    int pid = fork();
    if (pid == 0) {
      // All children send to same target simultaneously
      for (int j = 0; j < pings_per_proc; j++) {
        ping(target);
      }
      exit(0);
    }
  }
  
  // Wait for all children
  for (int i = 0; i < num_procs; i++) {
    wait(0);
  }
  
  pause(2000);  // Give plenty of time
  uint64 after = pong(target);
  uint64 expected = before + (num_procs * pings_per_proc);
  
  if (after == expected) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld (lost %ld IPIs)\n", 
           expected, after, expected - after);
    test_fail("atomic operations failed - race detected");
  }
}

void
test_rapid_self_ping_no_deadlock(void)
{
  test_start("Rapid self-ping (no deadlock test)");
  
  // This specifically tests that self-targeting doesn't deadlock
  int my_hart = 0;  // Assuming we run on hart 0
  uint64 before = pong(my_hart);
  int count = 50;
  
  // Send many self-pings rapidly
  for (int i = 0; i < count; i++) {
    ping(my_hart);
  }
  
  pause(500);
  uint64 after = pong(my_hart);
  
  if (after == before + count) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld\n", before + count, after);
    test_fail("self-ping failed or deadlocked");
  }
}

void
test_multiple_processes_ping(void)
{
  test_start("Multiple processes pinging same hart");
  
  int hart = 1;
  uint64 before = pong(hart);
  int num_procs = 5;
  int pings_per_proc = 10;
  
  for (int i = 0; i < num_procs; i++) {
    int pid = fork();
    if (pid == 0) {
      // Child
      for (int j = 0; j < pings_per_proc; j++) {
        ping(hart);
      }
      exit(0);
    }
  }
  
  // Wait for all children
  for (int i = 0; i < num_procs; i++) {
    wait(0);
  }
  
  pause(500);
  uint64 after = pong(hart);
  uint64 expected = before + (num_procs * pings_per_proc);
  
  if (after == expected) {
    test_pass();
  } else {
    printf("Expected %ld, got %ld (lost %ld IPIs)\n", 
           expected, after, expected - after);
    test_fail("lost IPIs in multi-process test");
  }
}

void
test_pong_before_ping(void)
{
  test_start("Pong before any ping (initial state)");
  
  // Just check that pong works without crash
  uint64 count = pong(0);
  
  // Should return some value >= 0
  if (count >= 0) {
    test_pass();
  } else {
    test_fail("negative count");
  }
}

void
test_alternating_harts(void)
{
  test_start("Alternating pings between two harts");
  
  uint64 before0 = pong(0);
  uint64 before1 = pong(1);
  
  for (int i = 0; i < 10; i++) {
    ping(0);
    ping(1);
  }
  
  pause(200);
  
  uint64 after0 = pong(0);
  uint64 after1 = pong(1);
  
  if (after0 == before0 + 10 && after1 == before1 + 10) {
    test_pass();
  } else {
    printf("Hart 0: %ld -> %ld, Hart 1: %ld -> %ld\n", 
           before0, after0, before1, after1);
    test_fail("counter mismatch");
  }
}

int
main(void)
{
  printf("=== Ping/Pong IPI Test Suite ===\n\n");
  
  // Basic tests
  test_pong_before_ping();
  test_basic_ping_pong();
  test_self_ping();
  
  // Multiple pings
  test_multiple_pings();
  test_rapid_pings();
  test_interleaved_ping_pong();
  
  // Multi-hart tests
  test_ping_all_harts();
  test_concurrent_pings_different_harts();
  test_alternating_harts();
  
  // Error handling
  test_invalid_hart_negative();
  test_invalid_hart_large();
  test_pong_invalid_hart();
  
  // Stress tests
  test_many_pings_single_hart();
  
  // Multi-process tests
  test_fork_ping();
  test_multiple_processes_ping();
  
  // Concurrency and atomicity tests
  test_concurrent_ping_same_target();
  test_atomic_pending_increment();
  test_rapid_self_ping_no_deadlock();
  
  printf("\n=== All tests passed! ===\n");
  exit(0);
}

