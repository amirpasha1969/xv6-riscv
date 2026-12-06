// Run directly from the MLFQ shell with CPUS=1. A running FCFS parent
// can hold the CPU while its runnable children accumulate waiting time.
#include "kernel/types.h"
#include "kernel/param.h"
#include "kernel/pinfo.h"
#include "user/user.h"

static struct pinfo table[NPROC];

static int
queue_of(int pid, int *parent)
{
  int n = getprocs(table, NPROC);
  for (int i = 0; i < n; i++) {
    if (table[i].pid == pid) {
      if (parent)
        *parent = table[i].ppid;
      return table[i].queue;
    }
  }
  return -1;
}

static void
spin_until(uint deadline)
{
  while ((int)(deadline - uptime()) > 0)
    ;
}

static int
aging(void)
{
  int child = fork();
  if (child < 0)
    return 0;
  if (child == 0)
    exit(0);

  uint start = uptime();
  int initial = queue_of(child, 0);
  spin_until(start + AGING_LIMIT + 2);
  int middle = queue_of(child, 0);
  spin_until(start + 2 * AGING_LIMIT + 2);
  int final = queue_of(child, 0);
  wait(0);
  printf("aging pid=%d: initial Q%d, after %d ticks Q%d, after %d ticks Q%d\n",
         child, initial, AGING_LIMIT + 2, middle, 2 * AGING_LIMIT + 2, final);
  return initial == 3 && middle == 2 && final == 1;
}

struct sample {
  int id;
  uint work;
};

static int
sjf(void)
{
  int channel[2], children[2], created = 0, ok = 1;
  uint work[2] = {0, 0};
  if (pipe(channel) < 0)
    return 0;
  uint release_at = uptime() + AGING_LIMIT + 10;
  uint deadline = release_at + 120;
  for (int id = 0; id < 2; id++) {
    int pid = fork();
    if (pid < 0) {
      ok = 0;
      break;
    }
    if (pid == 0) {
      close(channel[0]);
      struct sample result = {id, 0};
      while ((int)(deadline - uptime()) > 0)
        result.work++;
      write(channel[1], &result, sizeof(result));
      close(channel[1]);
      exit(0);
    }
    children[created++] = pid;
    if (setsched(pid, id == 0 ? 1 : 8, 80) < 0)
      ok = 0;
  }
  close(channel[1]);
  spin_until(release_at);
  for (int i = 0; i < created; i++)
    if (queue_of(children[i], 0) != 2)
      ok = 0;
  for (int i = 0; i < created; i++) {
    struct sample result;
    if (read(channel[0], &result, sizeof(result)) != sizeof(result) ||
        result.id < 0 || result.id > 1) {
      ok = 0;
      break;
    }
    work[result.id] = result.work;
  }
  close(channel[0]);
  for (int i = 0; i < created; i++)
    wait(0);
  printf("SJF work: burst=1 %d, burst=8 %d\n", work[0], work[1]);
  return ok && work[0] > work[1] && work[1] > 0;
}

int
main(void)
{
  int parent = -1;
  int own = queue_of(getpid(), &parent);
  int shell = queue_of(parent, 0);
  printf("shell pid=%d Q%d, test pid=%d Q%d\n", parent, shell, getpid(), own);
  if (shell != 1 || own != 3) {
    printf("Run mlfqtest directly from the MLFQ shell with CPUS=1\n");
    exit(1);
  }
  int promoted = aging();
  int preferred = sjf();
  int ok = promoted && preferred;
  printf("mlfqtest: %s\n", ok ? "PASS" : "FAIL");
  exit(ok ? 0 : 1);
}
