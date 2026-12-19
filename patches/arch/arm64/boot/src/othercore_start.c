/*
 * 本文件是 upstream v0.8.0 的 arch/arm64/boot/src/othercore_start.c 的修改版。
 * 改动集中在 run_on_other_cpu() 里 PSCI CPU_ON 之前的 6 个补丁块（见 patches/README.md）。
 * 每一块都先校验原指令编码，不匹配就打印 "... is not there"，不盲改。
 */

/* Part of the loader (included by loader.c, not compiled alone): the kernel on another core: started through the firmware's power interface, watched. */
/* For the record: how much the kernel on the other core has logged so far, and the end of it. */
static void
note_kernel_progress(const struct kernel_live *live, uint64_t slide, uint64_t seconds)
{
	const char *log;
	uint32_t len, from;

	if (live == NULL) {
		print("%d s\n", seconds);
		return;
	}
	log = (const char *)(live->log + slide);
	/* its first words are written with the caches off: look at memory */
	flush_dcache(live->log_len + slide, live->log_len + slide + 4);
	len = *(volatile uint32_t *)(live->log_len + slide);
	if (len > live->log_head + live->log_ring) {
		len = 0;
	}
	from = len > 240 ? len - 240 : 0;
	flush_dcache((uint64_t)(uintptr_t)log + from, (uint64_t)(uintptr_t)log + len);
	flush_dcache((uint64_t)(uintptr_t)&live->crumb, (uint64_t)(uintptr_t)&live->crumb + 8);
	print("%d s: the kernel has logged %d bytes, heartbeat %d, crumb %d; the last of it:\n", seconds, (uint64_t)len,
	    live->heartbeat, *(volatile uint64_t *)&live->crumb);
	for (uint32_t i = from; i < len; i++) {
		put_char(log[i] >= 0x20 && log[i] < 0x7f ? log[i] : log[i] == '\n' ? '\n' : '.');
	}
	print("\n");
}

/* A call of the firmware's power interface, the way this platform makes them. */
static int64_t
psci_call(uint64_t function, uint64_t a1, uint64_t a2, uint64_t a3)
{
	int64_t status;

	if (PLAT->psci_hvc) {
		register uint64_t x0 __asm__("x0") = function;
		register uint64_t x1 __asm__("x1") = a1;
		register uint64_t x2 __asm__("x2") = a2;
		register uint64_t x3 __asm__("x3") = a3;

		__asm__ volatile ("hvc #0" : "+r" (x0), "+r" (x1), "+r" (x2), "+r" (x3)
                        : : "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17");
		status = (int64_t)x0;
	} else {
		smc_x3 = a3;
		status = (int64_t)smc_call(function, a1, a2, NULL, NULL);
		smc_x3 = 0;
	}
	return status;
}

/*
 * Run the kernel on the core with that MPIDR and wait until it is back. Returns 0 when it has
 * been and gone (the caller goes on as after loader_return_stub), a negative number if the
 * firmware refused to start the core, OTHER_CPU_NOT_STARTED, or OTHER_CPU_HUNG: then the kernel
 * is still sitting on that core, but what it logged is there to be read (loader_ctx, as after a
 * return). `live` is where the kernel shows its signs of life, if it has such a place;
 * `budget` is how many seconds it has said it will run.
 */
static int64_t
run_on_other_cpu(uint64_t mpidr, uint64_t entry, uint64_t boot_args_pa, const struct kernel_live *live, uint64_t slide,
    uint64_t budget)
{
	uint64_t daif = 0, group1 = 0, started, last_pet, last_battery, last_beat_at, last_beat = 0, noted = 0;
	int64_t status;
	int arrived = 0, watching_only = 0;

	running_live = live;
	running_slide = slide;
	other_cpu_start.entry = entry;
	other_cpu_start.boot_args = boot_args_pa;
	other_cpu_start.probe_keys_pa = g_probe_keys_pa;                 /* darwin probe inputs */
	other_cpu_probe_key0 = other_cpu_probe_key1 = other_cpu_probe_autia = 0;
	other_cpu_stage = 0;
	other_cpu_done = 0;
	psci_by_hvc = PLAT->psci_hvc;
	/* that core starts with its caches off: all it reads must be in memory, not in this core's cache */
	clean_dcache((uint64_t)(uintptr_t)&other_cpu_probe_key0, (uint64_t)(uintptr_t)&other_cpu_probe_key0 + 8);
	clean_dcache((uint64_t)(uintptr_t)&other_cpu_probe_key1, (uint64_t)(uintptr_t)&other_cpu_probe_key1 + 8);
	clean_dcache((uint64_t)(uintptr_t)&other_cpu_probe_autia, (uint64_t)(uintptr_t)&other_cpu_probe_autia + 8);
	clean_dcache((uint64_t)(uintptr_t)&other_cpu_start, (uint64_t)(uintptr_t)&other_cpu_start + sizeof(other_cpu_start));
	clean_dcache((uint64_t)(uintptr_t)&other_cpu_stage, (uint64_t)(uintptr_t)&other_cpu_stage + 8);
	clean_dcache((uint64_t)(uintptr_t)&other_cpu_done, (uint64_t)(uintptr_t)&other_cpu_done + 8);
	clean_dcache((uint64_t)(uintptr_t)&psci_by_hvc, (uint64_t)(uintptr_t)&psci_by_hvc + 8);
	clean_dcache((uint64_t)(uintptr_t)&other_cpu_entry, (uint64_t)(uintptr_t)&other_cpu_entry + 0x1000);
	for (int k = 0; k < 8; k++) {
		secondary_probe[k] = 0;
	}
	clean_dcache((uint64_t)(uintptr_t)secondary_probe, (uint64_t)(uintptr_t)secondary_probe + sizeof(secondary_probe));
	/* what the kernel's other cores read with their caches off on the way in (secondary_cpu_entry) */
	clean_dcache((uint64_t)(uintptr_t)&secondary_cpu_entry, (uint64_t)(uintptr_t)&secondary_cpu_entry + 0x100);
	clean_dcache((uint64_t)(uintptr_t)&g_probe_keys_pa, (uint64_t)(uintptr_t)&g_probe_keys_pa + 8);
	clean_dcache((uint64_t)(uintptr_t)loader_ctx, (uint64_t)(uintptr_t)loader_ctx + 64);
	clean_dcache((uint64_t)(uintptr_t)loader_ctx, (uint64_t)(uintptr_t)loader_ctx + sizeof(loader_ctx));

	/*
	 * A sign of life that needs nothing from the kernel: the first thing _start_first_cpu writes (with
	 * the MMU as it finds it) is the 2 KB clear of _bootstrap_pagetables, then the L1 table entry built
	 * in its first 8 bytes. Three states of page0[0] tell how far it got:
	 *   0xcafebabe00000001 - not even the clear loop ran: it stopped before, at its first reads;
	 *   0                  - cleared, no L1 entry: it stopped between the clear and the table entry;
	 *   0x...003           - an L1 table descriptor: it built the table.
	 * page0[1] and the control word past the 2 KB are never touched by it: they prove the read is real.
	 */
#define LIVE_PROBE_PA   0x8c31d6000ULL          /* _bootstrap_pagetables, va fffffff0071d6000 */
#define LIVE_PROBE_M0   0xcafebabe00000001ULL
#define LIVE_PROBE_M1   0xcafebabe00000002ULL
#define LIVE_PROBE_MC   0xcafebabe00000003ULL
	{
		volatile uint64_t *probe = (volatile uint64_t *)(uintptr_t)LIVE_PROBE_PA;

		probe[0] = LIVE_PROBE_M0;
		probe[1] = LIVE_PROBE_M1;
		probe[0x100] = LIVE_PROBE_MC;
		clean_dcache(LIVE_PROBE_PA, LIVE_PROBE_PA + 0x10);
		clean_dcache(LIVE_PROBE_PA + 0x800, LIVE_PROBE_PA + 0x810);
		flush_dcache(LIVE_PROBE_PA, LIVE_PROBE_PA + 0x10);
		flush_dcache(LIVE_PROBE_PA + 0x800, LIVE_PROBE_PA + 0x810);
		print("probe written: %x %x %x (read back at once)\n", probe[0], probe[1], probe[0x100]);
	}

	/*
	 * _start_first_cpu writes SCTLR_EL1 = 0x3454593d and then requires to read exactly that back,
	 * spinning on `b.ne .` otherwise (common_start+0x170, va fffffff00755249c). On this phone some
	 * of those bits do not stick, so the kernel spins there for ever with nothing written anywhere.
	 * Skip the check: nop the branch (kernel text in RAM only, no partition is touched).
	 */
	{
		volatile uint32_t *spin = (volatile uint32_t *)(uintptr_t)0x8c355249cULL;

		if (*spin == 0x54000001u) {
			*spin = 0xd503201fu;
			clean_dcache(0x8c3552498ULL, 0x8c35524a0ULL);
			print("patched the SCTLR readback spin at 8c355249c\n");
		} else {
			print("the SCTLR readback spin is not there: %x at 8c355249c\n", *spin);
		}
	}

	/*
	 * Mark the last static-init entry the kernel called. _static_if_init (va fffffff00739487c) walks the
	 * table at va fffffff0094d8a18 (pa 8c54d8a18) and calls every entry: `ldr x8,[x21],#8; mov x0,x19;
	 * blr x8`. Replacing the mov with `stur x21,[x21,#-8]` stamps the entry just used with a pointer into
	 * the table itself, so after it hangs the stamped slot says which entry it died in; the original
	 * pointer there names the function.
	 */
	{
		volatile uint32_t *walk = (volatile uint32_t *)(uintptr_t)0x8c3394904ULL;	/* mov x0, x19 */

		if (*walk == 0xaa1303e0u) {
			*walk = 0xf81fa2b5u;		/* stur x21, [x21, #-8] */
			clean_dcache(0x8c3394900ULL, 0x8c3394908ULL);
			print("static-init walker marked at 8c3394904\n");
		} else {
			print("the static-init walker is not where expected: %x at 8c3394904\n", *walk);
		}
	}

	/*
	 * Breadcrumbs inside _arm_init itself (va fffffff007545120), same trick: replace instructions that
	 * only touch the stack with `str x25, [x20, #off]` - x25 holds _bootstrap_pagetables' physical
	 * address there, x20 the boot_args pointer - so the words land at 8c7a78470 / 8c7a78478 and say
	 * whether the frame got past the canary load at fffffff00754514c.
	 */
	{
		volatile uint32_t *arm_a = (volatile uint32_t *)(uintptr_t)0x8c3545154ULL;	/* stp xzr, xzr, [sp, #0x38] */
		volatile uint32_t *arm_b = (volatile uint32_t *)(uintptr_t)0x8c3545158ULL;	/* str wzr, [sp, #0x34]      */

		if (*arm_a == 0xa903ffffu) {
			*arm_a = 0xf9023a99u;		/* str x25, [x20, #0x470] */
			clean_dcache(0x8c3545154ULL, 0x8c3545158ULL);
			print("breadcrumb C in place at 8c3545154\n");
		} else {
			print("breadcrumb C is not there: %x at 8c3545154\n", *arm_a);
		}
		if (*arm_b == 0xb90037ffu) {
			*arm_b = 0xf9023e99u;		/* str x25, [x20, #0x478] */
			clean_dcache(0x8c3545158ULL, 0x8c354515cULL);
			print("breadcrumb D in place at 8c3545158\n");
		} else {
			print("breadcrumb D is not there: %x at 8c3545158\n", *arm_b);
		}
	}

	/*
	 * Two breadcrumbs between the checkpoint-5 return and the final ret, so that the next boot says
	 * which of these few instructions the core actually reaches. Each one replaces a harmless
	 * instruction with `str x1, [x20, #off]`: x1 holds 0x3454593d at that point and x20 holds the
	 * physical address of boot_args, so the word shows up at 8c7a78460 / 8c7a78468.
	 */
	{
		volatile uint32_t *crumb_a = (volatile uint32_t *)(uintptr_t)0x8c35524a0ULL;	/* mov x0, #0x300000   */
		volatile uint32_t *crumb_b = (volatile uint32_t *)(uintptr_t)0x8c35524acULL;	/* mrs x12, midr_el1   */

		if (*crumb_a == 0xd2a00600u) {
			*crumb_a = 0xf9023281u;		/* str x1, [x20, #0x460]   reached the cpacr write */
			clean_dcache(0x8c35524a0ULL, 0x8c35524a8ULL);
			print("breadcrumb A in place at 8c35524a0\n");
		} else {
			print("breadcrumb A is not there: %x at 8c35524a0\n", *crumb_a);
		}
		if (*crumb_b == 0xd538000cu) {
			*crumb_b = 0xf9023681u;		/* str x1, [x20, #0x468]   reached midr read */
			clean_dcache(0x8c35524a8ULL, 0x8c35524b0ULL);
			print("breadcrumb B in place at 8c35524ac\n");
		} else {
			print("breadcrumb B is not there: %x at 8c35524ac\n", *crumb_b);
		}
	}

	/*
	 * common_start ends by computing its way back to _arm_init out of boot_args
	 * (x0 = boot_args + virtBase - physBase at va fffffff0075524b4, then `ret`). With the boot_args
	 * this loader hands over that sum is 0x4ba78000 - inside memory, but not at _arm_init - so the
	 * core lands in nothing and dies without writing a byte. Hand it the kernel's own virtual
	 * address of _arm_init instead (x30 = 0xfffffff007545120, then ret): after the SCTLR write the
	 * core is fetching at its virtual addresses anyway. RAM only, no partition is touched.
	 */
	{
		static const uint32_t back_to_arm_init[5] = {
			0xd28a241eu,		/* movz x30, #0x5120               */
			0xf2a0ea9eu,		/* movk x30, #0x0754, lsl #16      */
			0xf2dffe1eu,		/* movk x30, #0xfff0, lsl #32      */
			0xf2fffffeu,		/* movk x30, #0xffff, lsl #48      */
			0xd65f03c0u,		/* ret                             */
		};
		volatile uint32_t *w = (volatile uint32_t *)(uintptr_t)0x8c35524b0ULL;
		uint32_t i;

		if (w[0] == 0xb5000095u && w[3] == 0xd65f03c0u) {
			for (i = 0; i < 5; i++) {
				w[i] = back_to_arm_init[i];
			}
			clean_dcache(0x8c35524b0ULL, 0x8c35524c4ULL);
			print("patched the way back to _arm_init: x30 = fffffff007545120, then ret\n");
		} else {
			print("the way back from common_start is not there: %x %x at 8c35524b0\n", w[0], w[3]);
		}
	}

	/* the last argument arrives in that core's x0 */
	status = psci_call(PSCI_CPU_ON, mpidr, (uint64_t)(uintptr_t)&other_cpu_entry, (uint64_t)(uintptr_t)&other_cpu_start);

	started = last_pet = last_battery = last_beat_at = READ_SYSREG(CNTVCT_EL0);
	block_area.watch.magic = WATCH_MAGIC;
	block_area.watch.freq = READ_SYSREG(CNTFRQ_EL0);
	block_area.watch.beats = 0;
	watch_stage(WATCH_PASS, 0);
	print("core %x: the firmware answers %d to the request to start it\n", mpidr, (uint64_t)status);
	if (PLAT->log_other_cpu) {
		flush_log();
	}
	while (status == 0) {
		block_area.watch.beats++;
		watch_stage(WATCH_PASS, 0);
		/*
		 * The first seconds are the ones in which a new arrangement goes wrong, and a machine
		 * that resets takes this loader's memory with it: where there is storage for the log,
		 * what the kernel is seen to do goes there as it happens. That needs UEFI's services,
		 * so until NOTE_SECONDS are over this core keeps its interrupts.
		 */
		if (!watching_only && seconds_since(started) >= noted + 2) {
			noted = seconds_since(started);
			if (PLAT->log_other_cpu) {
				if (!arrived) {
					print("%d s: the core has not arrived\n", noted);
				} else {
					note_kernel_progress(live, slide, noted);
				}
				flush_log();
			}
		}
		/*
		 * After that this core only watches: no interrupts (the kernel reprograms the interrupt
		 * controller's shared half; UEFI's handlers had better not run on top of that for long).
		 */
		if (!watching_only && seconds_since(started) >= NOTE_SECONDS) {
			watching_only = 1;
			daif = READ_SYSREG(DAIF);
			__asm__ volatile ("msr daifset, #0xf");
			group1 = READ_SYSREG(S3_0_C12_C12_7);          /* ICC_IGRPEN1_EL1 */
			__asm__ volatile ("msr S3_0_C12_C12_7, %0\nisb" : : "r" ((uint64_t)0));
		}
		/* both are written by a core with its caches off: look at memory, not at our copy */
		flush_dcache((uint64_t)(uintptr_t)&other_cpu_done, (uint64_t)(uintptr_t)&other_cpu_done + 8);
		if (other_cpu_done) {
			/* what the kernel returned, written the same way */
			flush_dcache((uint64_t)(uintptr_t)&loader_ctx[CTX_LOG_PA], (uint64_t)(uintptr_t)&loader_ctx[CTX_KSP + 1]);
			break;
		}
		if (!arrived) {
			flush_dcache((uint64_t)(uintptr_t)&other_cpu_stage, (uint64_t)(uintptr_t)&other_cpu_stage + 8);
			arrived = other_cpu_stage != 0;
			if (!arrived && seconds_since(started) >= START_SECONDS) {
				status = OTHER_CPU_NOT_STARTED;
			}
		}
		/*
		 * The watchdog is this core's to feed for as long as the kernel is expected to run:
		 * the kernel does it too, but whether that counts from another core is not known.
		 * After that a kernel that neither returns nor hangs visibly meets the watchdog.
		 */
		if (wdt_armed && seconds_since(last_pet) >= 5 && seconds_since(started) < budget + 60) {
			watch_stage(WATCH_WDT, 0);
			wdt_pet();
			last_pet = READ_SYSREG(CNTVCT_EL0);
		}
		/* Qualcomm's UEFI charger stack owns the PMIC/GLINK side; keep XNU's cache live. */
		if (charger_enabled && seconds_since(last_battery) >= 5 && hc_list_is_uefis()) {
			/* (not while the kernel's own transfer list is in: Qualcomm's DXEs are not to touch the storage) */
			watch_stage(WATCH_CHARGER, 0);
			charger_poll();
			last_battery = READ_SYSREG(CNTVCT_EL0);
		}
		if (arrived && live != NULL) {
			if (live->heartbeat != last_beat) {
				last_beat = live->heartbeat;
				last_beat_at = READ_SYSREG(CNTVCT_EL0);
			} else if (seconds_since(last_beat_at) >= SILENCE_SECONDS) {
				log_of_hung_kernel(live, slide);
				status = OTHER_CPU_HUNG;
			}
			/*
			 * ... or beats and never comes back: its way out (the drivers stopped, the store saved) has bounds of its own,
			 * but locks a stuck thread may hold. Its time and three minutes for the way out, then it is taken for hung.
			 */
			if (status == 0 && budget != 0 && seconds_since(started) >= budget + OVERDUE_SECONDS) {
				print("the kernel's time was %d s, and %d s later it has not come back: taken for hung\n", (uint64_t)budget,
				    (uint64_t)OVERDUE_SECONDS);
				log_of_hung_kernel(live, slide);
				status = OTHER_CPU_HUNG;
			}
		}
		if (block_enabled) {
			watch_stage(WATCH_BLOCK, 0);
			block_poll();
		}
		watch_stage(WATCH_USB, 0);
		usb_poll_command();
		watch_stage(WATCH_PAUSE, 0);
		if (block_enabled) {
			/*
			 * The pause is spent looking at the kernel's mailbox: with one look a pass, a
			 * request waited 60-75 us on average before this core noticed it, more than a
			 * 4 KB ReadBlocks takes (27 us). Same length of pause as below.
			 */
			for (int k = 0; k < 64; k++) {
				block_poll();
				for (volatile int i = 0; i < 300; i++) {
				}
			}
		} else {
			for (volatile int i = 0; i < 20000; i++) {
			}
		}
	}
	running_live = NULL;

	if (watching_only) {
		__asm__ volatile ("msr S3_0_C12_C12_7, %0\nisb" : : "r" (group1));
		__asm__ volatile ("msr daif, %0" : : "r" (daif));
	}
	/* what the page the kernel builds its bootstrap tables in says now (see LIVE_PROBE_PA) */
	{
		volatile uint64_t *probe = (volatile uint64_t *)(uintptr_t)LIVE_PROBE_PA;

		flush_dcache(LIVE_PROBE_PA, LIVE_PROBE_PA + 0x10);
		flush_dcache(LIVE_PROBE_PA + 0x800, LIVE_PROBE_PA + 0x810);
		print("probe: _bootstrap_pagetables[0] %x [1] %x control %x (1: clear loop not run, 0: cleared only, ...003: table built)\n",
		    probe[0], probe[1], probe[0x100]);
	}
	/* darwin: report the core-200 PAC probe (written by the stub with its caches off) */
	flush_dcache((uint64_t)(uintptr_t)&other_cpu_probe_key0, (uint64_t)(uintptr_t)&other_cpu_probe_key0 + 8);
	flush_dcache((uint64_t)(uintptr_t)&other_cpu_probe_key1, (uint64_t)(uintptr_t)&other_cpu_probe_key1 + 8);
	flush_dcache((uint64_t)(uintptr_t)&other_cpu_probe_autia, (uint64_t)(uintptr_t)&other_cpu_probe_autia + 8);
	print("pac: CORE200-PROBEv6 pacib_zero=%x pacib_real=%x pacia_zero=%x (fault lr 1aac2370073e3604)\n",
	    other_cpu_probe_key0, other_cpu_probe_key1, other_cpu_probe_autia);
	return status;
}
