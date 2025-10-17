#!/usr/bin/python3

#----------------------------------------------------------------
#
#  4190.307 Operating Systems (Fall 2025)
#
#  Project #3: The Road to Balance
#
#  October 16, 2025
#
#  Jin-Soo Kim
#  Systems Software & Architecture Laboratory
#  Dept. of Computer Science and Engineering
#  Seoul National University
#
#----------------------------------------------------------------

import sys
import numpy as np
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D

MAXCPU=4

def draw(file, figfile):
    data = { c:[] for c in range(MAXCPU) }
    ovdata = { c:[] for c in range(MAXCPU) }
    pidset = set()
    cpuset = set()
    lineno = 0

    t = [0] * MAXCPU;
    p = [0] * MAXCPU;
    tov = [0] * MAXCPU;

    with open(file) as f:
        for line in f:
            lineno += 1
            line = line.strip().replace('$', '')
            if line:
                w = line.split()

                if (not w[0].isnumeric()):
                    continue;

                time = int(w[0])/1000000.0
                pid = int(w[1])
                action = w[2]
                cpu = int(w[4])
                if (pid < 3):       # ignore init, sh
                    continue

                if action == 'starts':
                    if (pid == 9999):
                        tov[cpu] = time
                    else:
                        t[cpu] = time
                        p[cpu] = pid
                elif action == 'ends':
                    if (pid == 9999):
                        ovdata[cpu].append((tov[cpu], time, pid))
                    elif (pid == p[cpu]) and (t[cpu] < time):
                        # make the short interval visible
                        if (time - t[cpu] < 0.01):
                            time = t[cpu] + 0.01
                        data[cpu].append((t[cpu], time, pid))
                        pidset.add(pid)
                        cpuset.add(cpu)
                else:
                    print(f'Unknown string "{action}" in line {lineno}')
                    sys.exit(0)

    if (not data):
        print('No valid log data in xv6.log')
        sys.exit(0)

    mintime = min(data[cpu][0][0] for cpu in cpuset)
    maxtime = max(data[cpu][-1][1] for cpu in cpuset)
    if (maxtime - mintime < 5.0):
        maxtime = mintime + 5.0

    cpuset = list(range(MAXCPU))
    ncpu = len(cpuset)
    fig, axs = plt.subplots(max(cpuset)+1, 1, figsize=(20, ncpu*1.5), sharex=False, squeeze=False)
    plt.subplots_adjust(left=0.1, right=0.9, top=0.9, bottom=0.1, wspace=0.5, hspace=0.2)
    axs = axs[:, 0]
    ylabels = [ "Core "+str(cpu) for cpu in range(max(cpuset)+1)]
    colors = [plt.cm.tab20(i / len(pidset)) for i in range(len(pidset))]

    for i in range(max(cpuset)+1):
        axs[i].set_xlim(left=int(mintime), right=int(maxtime)+1)
        axs[i].set_xticks(list(range(int(mintime), int(maxtime)+1, 5)))
        axs[i].tick_params(axis='x', which='minor', bottom=True, direction='out', length=2)

        axs[i].spines['top'].set_visible(False)
        axs[i].spines['left'].set_visible(False)
        axs[i].spines['right'].set_visible(False)

        axs[i].set_ylim(bottom=0, top=1.2)
        axs[i].set_yticks([])
        axs[i].set_ylabel(ylabels[i])
        axs[i].minorticks_on()

        # data = { core:[(start, end, pid), ...], ... }
        for x, pid in enumerate(sorted(pidset)):
            for entry in data[i]:
                if entry[2] == pid:
                    axs[i].barh(0, entry[1]-entry[0], left=entry[0], height=1, color=colors[x])

        # migration overhead
        for entry in ovdata[i]:
            if entry[2] == 9999:
                if (entry[0] < mintime or entry[1] > maxtime):
                    continue;
                axs[i].barh(0, entry[1]-entry[0], left=entry[0], height=1, color='black', alpha=0.1, hatch='..')

    fig.subplots_adjust(left=0.15) 
    legend_handles = [Line2D([0],[0], marker='s', linestyle='', markersize=10,
                      color=colors[x], label=f'PID {pid}') for x, pid in enumerate(sorted(pidset)) ]
    axs[MAXCPU-1].legend(handles=legend_handles, title='PIDs', loc='center left', 
            ncol=1 if len(pidset) < 20 else 2, bbox_to_anchor=(-0.18, 2.5), borderaxespad=0, frameon=True)
    plt.xlabel('Ticks')
    plt.savefig(figfile, format='png')
    plt.close()

if __name__=="__main__":
    if(len(sys.argv) > 3):
        print("usage : ./graph.py xv6.log graph.png")
    data = sys.argv[1] if len(sys.argv) > 1 else 'xv6.log'
    fig = sys.argv[2] if len(sys.argv) > 2 else 'graph.png'
    draw(data, fig)
    print("graph saved in the '%s' file" % fig);
