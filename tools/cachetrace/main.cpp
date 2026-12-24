/* ares's N64 without its window, writing down what each instruction of the ROM costs and why (docs/06, "Placed from
 * what really happens"). Built by build.sh with ares's own sources and ares.patch.
 *
 *   cachetrace <rom> <report> <from> <to>    from and to: numbers of the ROM's own lines "frame N: ... ms for 60 frames"
 *
 * What the ROM prints goes to the standard output. Up to `from` it runs as ares does; from there to `to`, with its
 * interpreter, slower and exact. The report, one line each, addresses as places in memory (hexadecimal):
 *   <address> <times run> <cycles> <instruction cache misses, at the start of its line> <data cache misses> <lines written back>
 *   D <address of 16 bytes> <times they were missing from the data cache>
 * RUNS=<file>: also every run of instructions, in order: where from and how many, two words each. For place.cpp.
 * With no report ("-") nothing is counted: a quick way to have a ROM's times, the same as ares's to 0.2%. */
#include <n64/n64.hpp>
#include <nall/file.hpp>
using namespace nall;

enum { SIZE = 0x800000 };
bool trace_on;
static unsigned ran[SIZE / 4], cycles[SIZE / 4], code_misses[SIZE / 32], data_misses[SIZE / 4], back[SIZE / 4], lines[SIZE / 16];
static FILE* runs;
static unsigned run_from = ~0u, run_to = ~0u;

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

static void report(const char* path) {
  FILE* f = fopen(path, "w");
  for(unsigned i = 0; i < SIZE / 4; i++) {
    unsigned code = i % 8 ? 0 : code_misses[i / 8];
    if(ran[i] || code) fprintf(f, "%x %u %u %u %u %u\n", i * 4, ran[i], cycles[i], code, data_misses[i], back[i]);
  }
  for(unsigned i = 0; i < SIZE / 16; i++) if(lines[i]) fprintf(f, "D %x %u\n", i * 16, lines[i]);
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
        if(frame == from && path[0] != '-') { trace_on = true; if(getenv("RUNS")) runs = fopen(getenv("RUNS"), "wb"); }
        if(frame == to) { if(trace_on) report(path); if(runs) fclose(runs); fflush(stdout); _exit(0); }
      }
      text = "";
    }
  }
};

int main(int argc, char** argv) {
  if(argc < 5) { fprintf(stderr, "usage: cachetrace <rom> <report or -> <from> <to>\n"); return 2; }
  Host host;
  ares::platform = &host;
  host.path = argv[2]; host.from = atol(argv[3]); host.to = atol(argv[4]);
  host.console = std::make_shared<vfs::directory>();
  host.cartridge = std::make_shared<vfs::directory>();
  host.console->append("pif.ntsc.rom", file::read(string{ARES_SOURCE, "/ares/System/Nintendo 64/pif.ntsc.rom"}));
  host.cartridge->setAttribute("title", "traced");
  host.cartridge->setAttribute("region", "NTSC");
  host.cartridge->setAttribute("cic", "CIC-NUS-6102");
  host.cartridge->append("program.rom", file::read(argv[1]));
  host.cartridge->append("save.ram", 131072);
  ares::Node::System root;
  ares::Nintendo64::option("Homebrew Mode", "true");
  ares::Nintendo64::option("Expansion Pak", "true");
  if(!ares::Nintendo64::load(root, "[Nintendo] Nintendo 64 (NTSC)")) return 1;
  auto slot = root->find<ares::Node::Port>("Cartridge Slot"); slot->allocate(); slot->connect();
  auto port = root->find<ares::Node::Port>("Controller Port 1");
  auto pad = port->allocate("Gamepad"); port->connect();
  auto pak = pad->find<ares::Node::Port>("Pak"); pak->allocate("Rumble Pak"); pak->connect();
  root->power();
  for(;;) { ares::Nintendo64::cpu.recompiler.enabled = !trace_on; root->run(); }
}
