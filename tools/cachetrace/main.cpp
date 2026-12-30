/* ares's N64 without its window, writing down what each instruction of the ROM costs and why (docs/06, "Placed from
 * what really happens"). Built by build.sh with ares's own sources and ares.patch.
 *
 *   cachetrace <rom> <report> <from> <to>    from and to: numbers of the ROM's own lines "frame N: ... ms for 60 frames", or the first after them
 *
 * What the ROM prints goes to the standard output. Up to `from` it runs as ares does; from there to `to`, with its
 * interpreter, slower and exact. The report, one line each, addresses as places in memory (hexadecimal):
 *   <address> <times run> <cycles> <instruction cache misses, at the start of its line> <data cache misses> <lines written back>
 *   D <address of 16 bytes> <times they were missing from the data cache>
 *   R <sum of the program> <place in it> <clocks the second processor (RSP) spent there, 187.5 million a second>
 *   B <address of 32 bytes> <clocks the RSP was busy while the main processor was there>
 * RUNS=<file>: also every run of instructions, in order: where from and how many, two words each. For place.cpp.
 * Killed (as timeout does), it says where the program was.
 * NOPAK=1: a console with 4 MB, without the Expansion Pak. PAL=1: a European console, 50 pictures a second.
 * With no report ("-") nothing is counted: a quick way to have a ROM's times, the same as ares's to 0.2%.
 *
 * After each of those lines comes one of ours, "drawing: ...": how long the drawing chip would have been busy on a console. ares
 * lets it draw in no time. Its commands are read here and charged what they were measured to cost on real ones, in its clocks,
 * 62.5 million a second (docs/06, "And the chip that paints"). Then where those clocks went, and how far behind it would have
 * been: here its commands wait for it on paper, for ares never makes anybody wait. And "others: ...", what the other processors
 * did meanwhile. All this is counted out here: it costs the ROM nothing. tasks.py puts it all in one table. */
#include <n64/n64.hpp>
#include <nall/file.hpp>
#include <csignal>
#include <unistd.h>
using namespace nall;

enum { SIZE = 0x800000 };
bool trace_on;
static unsigned ran[SIZE / 4], cycles[SIZE / 4], code_misses[SIZE / 32], data_misses[SIZE / 4], back[SIZE / 4], lines[SIZE / 16];
static FILE* runs;
static unsigned run_from = ~0u, run_to = ~0u;

/* The second processor: how long it runs, in which of its programs (told apart by a sum of what is loaded at 0x288 on, where the
 * SDK's queue puts them) and where; and what it, the cartridge and the drawing chip carry to and from memory. */
enum { PROGRAMS = 8, OVERLAY = 0x288, SUMMED = 0x500 };
static struct { unsigned sum; unsigned long long at[1024]; } programs[PROGRAMS];
static unsigned long long beside[SIZE / 32], rsp_clock, rsp_ran, rsp_waited; // beside: the RSP busy, by where the CPU is
static unsigned long long moved[2], moves[2], cartridge_clocks;
static int program = -1;
void trace_rsp(unsigned pc, unsigned clocks, bool halted, bool moving) {
  rsp_clock += clocks;
  if(halted) return;
  rsp_ran += clocks; if(moving) rsp_waited += clocks;
  if(!trace_on) return;
  if(program < 0) {
    unsigned sum = 2166136261u;
    for(unsigned i = OVERLAY; i < OVERLAY + SUMMED; i += 4) sum = (sum ^ ares::Nintendo64::rsp.imem.read<ares::Nintendo64::Word>(i)) * 16777619u;
    for(program = 0; program < PROGRAMS - 1 && programs[program].sum && programs[program].sum != sum; program++) {}
    programs[program].sum = sum;
  }
  programs[program].at[pc >> 2 & 1023] += clocks;
  beside[(ares::Nintendo64::cpu.ipu.pc & 0x1fffffff) % SIZE / 32] += clocks;
}
void trace_moved(unsigned who, unsigned bytes, unsigned clocks) { // 0: the RSP, 1: the cartridge
  moved[who] += bytes; moves[who]++; cartridge_clocks += clocks;
  if(!who) program = -1; // perhaps another program
}

void trace_code(unsigned at) { if(trace_on && at < SIZE) code_misses[at / 32]++; }
void trace_data(unsigned at, unsigned pc) { if(!trace_on) return; data_misses[pc % SIZE / 4]++; if(at < SIZE) lines[at / 16]++; }
void trace_back(unsigned pc) { if(trace_on) back[pc % SIZE / 4]++; }
void trace_step(unsigned pc, unsigned clocks) {
  unsigned at = pc & 0x1fffffff;
  if(runs) {
    if(at != run_to) {
      unsigned run[2] = {run_from, (run_to - run_from) / 4};
      if(run_from < SIZE) fwrite(run, sizeof run, 1, runs);
      run_from = at;
    }
    run_to = at + 4;
  }
  if(at < SIZE) { ran[at / 4]++; cycles[at / 4] += clocks / 2; }
}

/* The drawing chip's work, from its commands. For 16-bit pictures and no depth, which is all we draw. Clocks: 2.7 a command word, 11 a
 * primitive; a line of a triangle or rectangle 14, 26 if it reads the picture, and its pixels 1 each (2 in 2-cycle mode) or what memory
 * takes, 0.92 to write and 1.13 more to read; filling, 13.3 a line and 0.565 a pixel; loads as below. */
static struct { double clocks, pixels, mixed, lines, before, slowest; unsigned triangles, loads, syncs; double on_pixels, on_mixing, on_lines, on_loads, on_clears, on_changes, words, loaded, latest, crowded; } drawn;
static double free_at; // when it would be done with all it has been given, in its clocks
static struct { double done; } line[1 << 20]; static unsigned line_first, line_last; // the commands (words of 8 bytes) still waiting for it
static double painted; unsigned trace_painted() { return (unsigned long long)painted & 0xFFFFFF; } // what the chip's own counter would say (DPC_PIPE_BUSY)
static void draw_word(unsigned long long word);
void trace_draw(unsigned long long word) {
  double now = rsp_clock / 3.0, was = drawn.clocks;
  bool last = (word >> 56 & 63) == 0x29;
  draw_word(word);
  drawn.words++;
  if(free_at < now) free_at = now;
  free_at += drawn.clocks - was; painted += drawn.clocks - was;
  while(line_first != line_last && line[line_first % (1 << 20)].done <= now) line_first++;
  if(line_last - line_first < (1 << 20)) line[line_last++ % (1 << 20)].done = free_at;
  if((line_last - line_first) * 8.0 > drawn.crowded) drawn.crowded = (line_last - line_first) * 8.0;
  if(last && free_at - now > drawn.latest) drawn.latest = free_at - now;
}
static void draw_word(unsigned long long word) {
  static const unsigned char longer[16] = {4, 6, 12, 14, 12, 14, 20, 22}; // triangles 8 to 15: no shade, depth, texture; the same shaded
  static unsigned long long w[22]; static unsigned n, want;
  static unsigned cycles, reads; static int x0, y0, x1 = 4096, y1 = 4096; // 10.2
  drawn.clocks += 2.7;
  if(!n) { unsigned op = word >> 56 & 63; want = op >= 8 && op < 16 ? longer[op - 8] : op == 0x24 || op == 0x25 ? 2 : 1; }
  w[n++] = word;
  if(n < want) return;
  n = 0;
  double before = drawn.clocks;
  unsigned op = w[0] >> 56 & 63;
  auto lines = [&](double count, double pixels) {
    drawn.lines += count; drawn.pixels += pixels; if(reads) drawn.mixed += pixels;
    if(cycles == 3) { double c = count * 13.3 + pixels * 0.565; drawn.clocks += c; drawn.on_clears += c; return; }
    if(cycles == 2) { double c = count * 8 + pixels * 0.58; drawn.clocks += c; drawn.on_pixels += c; return; }
    double memory = 0.92 + (reads ? 1.13 : 0), pipe = cycles + 1;
    double on_lines = count * (reads ? 26 : 14), on_pixels = pixels * (memory > pipe ? memory : pipe);
    drawn.clocks += on_lines + on_pixels; drawn.on_lines += on_lines; (reads ? drawn.on_mixing : drawn.on_pixels) += on_pixels;
  };
  if(op >= 8 && op < 16) {
    auto s = [](unsigned long long v, int bits) { return (int)((long long)(v << (64 - bits)) >> (64 - bits)); };
    int yl = s(w[0] >> 32, 14), ym = s(w[0] >> 16, 14), yh = s(w[0], 14);
    double xl = s(w[1] >> 32, 32) / 65536.0, dl = s(w[1], 32) / 65536.0, xh = s(w[2] >> 32, 32) / 65536.0, dh = s(w[2], 32) / 65536.0;
    double xm = s(w[3] >> 32, 32) / 65536.0, dm = s(w[3], 32) / 65536.0;
    int first = yh >> 2, top = first < y0 / 4 ? y0 / 4 : first, end = (yl + 3) >> 2, count = 0; double pixels = 0;
    if(end > (y1 + 3) / 4) end = (y1 + 3) / 4;
    for(int y = top; y < end; y++) {
      double a = xh + dh * (y - first), b = y * 4 + 2 < ym ? xm + dm * (y - first) : xl + dl * (y + 0.5 - ym / 4.0);
      if(a > b) { double c = a; a = b; b = c; }
      if(a < x0 / 4.0) a = x0 / 4.0;
      if(b > x1 / 4.0) b = x1 / 4.0;
      count++; if(b > a) pixels += b - a;
    }
    drawn.triangles++; drawn.clocks += 11; lines(count, pixels);
  } else if(op == 0x36 || op == 0x24 || op == 0x25) {
    int r = w[0] >> 44 & 4095, b = w[0] >> 32 & 4095, l = w[0] >> 12 & 4095, t = w[0] & 4095;
    if(l < x0) l = x0;
    if(t < y0) t = y0;
    if(cycles >= 2) r += 4, b += 4;
    if(r > x1) r = x1;
    if(b > y1) b = y1;
    drawn.clocks += 11;
    if(r > l && b > t) lines((b - t) / 4.0, (b - t) / 4.0 * (r - l) / 4.0);
  } else if(op == 0x2f) { cycles = w[0] >> 52 & 3; reads = w[0] >> 6 & 1; }
  else if(op == 0x2d) { x0 = w[0] >> 44 & 4095; y0 = w[0] >> 32 & 4095; x1 = w[0] >> 12 & 4095; y1 = w[0] & 4095; }
  else if(op == 0x33) { drawn.loads++; drawn.clocks += 15 + 0.43 * 2 * ((w[0] >> 12 & 4095) + 1); } // we load blocks as 16-bit texels
  else if(op == 0x30) { drawn.loads++; drawn.clocks += 54 + ((w[0] >> 14 & 1023) - (w[0] >> 46 & 1023) + 1); }
  else if(op == 0x34) { drawn.loads++; double rows = ((w[0] & 4095) - (w[0] >> 32 & 4095)) / 4.0 + 1, bytes = (((w[0] >> 12 & 4095) - (w[0] >> 44 & 4095)) / 4.0 + 1) * 2 * 0.43; drawn.clocks += 6 + rows * (bytes > 20.6 ? bytes : 20.6); }
  else if(op == 0x27) { drawn.syncs++; drawn.clocks += 50; }
  else if(op == 0x29) { double one = drawn.clocks - drawn.before; if(one > drawn.slowest) drawn.slowest = one; drawn.before = drawn.clocks; } // the end of a picture
  else if(op == 0x28) drawn.clocks += 33;
  else if(op == 0x26) drawn.clocks += 25;
  if(op == 0x33 || op == 0x30 || op == 0x34) {
    drawn.on_loads += drawn.clocks - before;
    drawn.loaded += op == 0x33 ? 2 * ((w[0] >> 12 & 4095) + 1) : op == 0x30 ? 2 * ((w[0] >> 14 & 1023) - (w[0] >> 46 & 1023) + 1) : (((w[0] & 4095) - (w[0] >> 32 & 4095)) / 4.0 + 1) * (((w[0] >> 12 & 4095) - (w[0] >> 44 & 4095)) / 4.0 + 1) * 2;
  }
  else if(op >= 0x26 && op <= 0x28) drawn.on_changes += drawn.clocks - before;
}

static void report(const char* path) {
  FILE* f = fopen(path, "w");
  for(unsigned i = 0; i < SIZE / 4; i++) {
    unsigned code = i % 8 ? 0 : code_misses[i / 8];
    if(ran[i] || code) fprintf(f, "%x %u %u %u %u %u\n", i * 4, ran[i], cycles[i], code, data_misses[i], back[i]);
  }
  for(unsigned i = 0; i < SIZE / 16; i++) if(lines[i]) fprintf(f, "D %x %u\n", i * 16, lines[i]);
  for(auto& p : programs) for(unsigned i = 0; i < 1024; i++) if(p.at[i]) fprintf(f, "R %x %x %llu\n", p.sum, i * 4, p.at[i]);
  for(unsigned i = 0; i < SIZE / 32; i++) if(beside[i]) fprintf(f, "B %x %llu\n", i * 32, beside[i]);
  fclose(f);
}

struct Host : ares::Platform {
  std::shared_ptr<vfs::directory> console, cartridge;
  const char* path; long from, to;
  string text; int crashed = 0;
  auto pak(ares::Node::Object n) -> std::shared_ptr<vfs::directory> override {
    return n->name() == "Nintendo 64" ? console : n->name().endsWith("Cartridge") ? cartridge : nullptr;
  }
  auto log(ares::Node::Debugger::Tracer::Tracer, string_view message) -> void override {
    for(char c : message) {
      putchar(c);
      if(c != '\n') { text.append(c); continue; }
      if(crashed && !--crashed) { fflush(stdout); _exit(3); }
      if(!crashed && text.find("CPU EXCEPTION")) crashed = 60;
      if(!crashed && text.beginsWith("FATAL")) crashed = 2; // the lines that say where; it would wait for ever after them
      long frame;
      if(sscanf(text.data(), "frame %ld:", &frame) == 1) {
        printf("drawing: %.0f ms of a console's chip, %.1f in the slowest picture; %.2f million pixels, %.2f of them mixed; %u triangles, %.0f lines, %u loads, %u changes\n",
          drawn.clocks / 62500, drawn.slowest / 62500, drawn.pixels / 1e6, drawn.mixed / 1e6, drawn.triangles, drawn.lines, drawn.loads, drawn.syncs);
        printf("drawing, ms: plain pixels %.0f, mixed %.0f, lines and corners %.0f, textures %.0f, clearing %.0f, waits to change %.0f; a picture ends at most %.1f ms after its last command, %.0f KB of commands waiting at most\n",
          drawn.on_pixels / 62500, drawn.on_mixing / 62500, drawn.on_lines / 62500, drawn.on_loads / 62500, drawn.on_clears / 62500, drawn.on_changes / 62500, drawn.latest / 62500, drawn.crowded / 1024);
        printf("others: RSP busy %.0f ms, %.0f of them with a transfer under way; KB moved: RSP %.0f in %llu, cartridge %.0f in %llu (%.0f ms), commands for the drawing chip %.0f, textures %.0f, pixels %.0f\n",
          rsp_ran / 187500.0, rsp_waited / 187500.0, moved[0] / 1024.0, moves[0], moved[1] / 1024.0, moves[1], cartridge_clocks / 187500.0, drawn.words / 128, drawn.loaded / 1024, (drawn.pixels + drawn.mixed) / 512);
        rsp_ran = rsp_waited = moved[0] = moved[1] = moves[0] = moves[1] = cartridge_clocks = 0;
        double left = drawn.clocks - drawn.before; drawn = {}; drawn.clocks = 0; drawn.before = -left;
        if(frame >= from && !trace_on && path[0] != '-') { trace_on = true; if(getenv("RUNS")) runs = fopen(getenv("RUNS"), "wb"); }
        if(frame >= to) { if(trace_on) report(path); if(runs) fclose(runs); fflush(stdout); _exit(0); }
      }
      text = "";
    }
  }
};

static void where(int) { //killed: a ROM that hangs may never come back from run()
  static bool said; if(said) return; said = true; //(timeout sends it twice)
  auto& cpu = ares::Nintendo64::cpu;
  printf("\nstopped from outside: the processor at %08x, called from %08x, stack %08x; the second processor at %03x%s\n", (u32)cpu.ipu.pc, (u32)cpu.ipu.r[31].u64, (u32)cpu.ipu.r[29].u64, (u32)ares::Nintendo64::rsp.ipu.pc, ares::Nintendo64::rsp.status.halted ? ", asleep" : "");
  if(getenv("DMEM")) for(u32 a = 0; a < 4096; a += 32) { //what the second processor has in its memory
    printf("dmem %03x:", a); for(u32 i = 0; i < 32; i += 4) printf(" %08x", (u32)ares::Nintendo64::rsp.dmem.read<ares::Nintendo64::Word>(a + i)); printf("\n");
  }
  fflush(stdout); _exit(3);
}

int main(int argc, char** argv) {
  if(argc < 5) { fprintf(stderr, "usage: cachetrace <rom> <report or -> <from> <to>\n"); return 2; }
  Host host;
  ares::platform = &host;
  host.path = argv[2]; host.from = atol(argv[3]); host.to = atol(argv[4]);
  host.console = std::make_shared<vfs::directory>();
  host.cartridge = std::make_shared<vfs::directory>();
  const bool pal = getenv("PAL");
  host.console->append("pif.ntsc.rom", file::read(string{ARES_SOURCE, "/ares/System/Nintendo 64/pif.ntsc.rom"}));
  host.console->append("pif.pal.rom", file::read(string{ARES_SOURCE, "/ares/System/Nintendo 64/pif.pal.rom"}));
  host.cartridge->setAttribute("title", "traced");
  host.cartridge->setAttribute("region", pal ? "PAL" : "NTSC");
  host.cartridge->setAttribute("cic", pal ? "CIC-NUS-7101" : "CIC-NUS-6102");
  host.cartridge->append("program.rom", file::read(argv[1]));
  host.cartridge->append("save.ram", 131072);
  ares::Node::System root;
  ares::Nintendo64::option("Homebrew Mode", "true");
  ares::Nintendo64::option("Expansion Pak", getenv("NOPAK") ? "false" : "true");
  if(!ares::Nintendo64::load(root, pal ? "[Nintendo] Nintendo 64 (PAL)" : "[Nintendo] Nintendo 64 (NTSC)")) return 1;
  auto slot = root->find<ares::Node::Port>("Cartridge Slot"); slot->allocate(); slot->connect();
  auto port = root->find<ares::Node::Port>("Controller Port 1");
  auto pad = port->allocate("Gamepad"); port->connect();
  auto pak = pad->find<ares::Node::Port>("Pak"); pak->allocate("Rumble Pak"); pak->connect();
  root->power();
  signal(SIGTERM, where);
  for(;;) { ares::Nintendo64::cpu.recompiler.enabled = !trace_on; root->run(); }
}
