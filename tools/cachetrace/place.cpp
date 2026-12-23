/* Where in the N64's instruction cache each function should start, from the list of what really ran (docs/06, "Placed
 * from what really happens").
 *
 *   place <pieces> <answer> <runs>...
 *
 * pieces: a line for each piece of the program, sorted: address and size (hexadecimal), as layout.py takes them from the
 * linker's map, and a 1 after them if it cannot be moved. runs: what cachetrace writes with RUNS=<file>, of this same ROM; several are added up. The answer: the
 * address of each piece that needs a place and the line of the cache (0 to 511) it should start at.
 *
 * The cache has 512 lines of 32 bytes, and each address has one place in it. So a line of the program that runs again is
 * still there unless something else that uses its place ran in between. For each pair of lines, `apart` counts how many
 * times that would have happened if they shared a place. Then each function goes, the busiest first, where it adds the
 * least, and they are moved one by one while that gets better. Tried four times from different orders; the best is
 * chosen by really following the lists, which is also what is printed. */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>
using std::vector;

enum { LINES = 512, FAR = 900 }; /* FAR: this many other lines in between, and it is gone wherever it is put */
struct Piece { unsigned at, size; int fixed = 0; vector<int> lines; double busy = 0; int place = 0; };
static vector<Piece> pieces;
static vector<int> owner, offset;  /* of each line that ran: its piece, and which of its lines */

static int piece_at(unsigned a) {
  int low = 0, high = (int)pieces.size() - 1;
  while(low < high) { int middle = (low + high + 1) / 2; if(pieces[middle].at <= a) low = middle; else high = middle - 1; }
  return a >= pieces[low].at && a < pieces[low].at + pieces[low].size ? low : -1;
}

/* The list as line after line, counted from the start of each piece, which will begin a line of the cache. */
static vector<int> lines_of(const char* path) {
  static vector<vector<int>> number;
  number.resize(pieces.size());
  FILE* f = fopen(path, "rb");
  if(!f) { perror(path); exit(1); }
  vector<int> out;
  unsigned run[2];
  int last = -1;
  while(fread(run, sizeof run, 1, f) == 1) for(unsigned a = run[0], end = a + run[1] * 4; a < end;) {
    int p = piece_at(a);
    if(p < 0) { a += 4; continue; }
    unsigned k = (a - pieces[p].at) / 32;
    if(number[p].empty()) number[p].assign((pieces[p].size + 31) / 32, -1);
    int& n = number[p][k];
    if(n < 0) { n = (int)owner.size(); owner.push_back(p); offset.push_back((int)k); pieces[p].lines.push_back(n); }
    if(n != last) out.push_back(last = n);
    a = pieces[p].at + std::min((k + 1) * 32, pieces[p].size);
  }
  fclose(f);
  return out;
}

int main(int argc, char** argv) {
  if(argc < 4) { fprintf(stderr, "usage: place <pieces> <answer> <runs>...\n"); return 2; }
  FILE* f = fopen(argv[1], "r");
  Piece one;
  if(!f) { perror(argv[1]); return 1; }
  for(char line[99]; fgets(line, sizeof line, f); one.fixed = 0) if(sscanf(line, "%x %x %d", &one.at, &one.size, &one.fixed) >= 2) pieces.push_back(one);
  fclose(f);
  vector<vector<int>> lists;
  for(int i = 3; i < argc; i++) lists.push_back(lines_of(argv[i]));
  const size_t n = owner.size();

  auto misses = [&](auto place, const char* what) {
    long total = 0;
    printf("%s:", what);
    for(auto& list : lists) {
      vector<int> held(LINES, -1);
      long m = 0;
      for(int l : list) if(held[place(l)] != l) { held[place(l)] = l; m++; }
      printf(" %ld", m);
      total += m;
    }
    printf(" misses\n");
    return total;
  };
  misses([&](int l) { return (pieces[owner[l]].at / 32 + offset[l]) % LINES; }, "as it was");

  vector<float> apart(n * n);
  for(auto& list : lists) { /* the lines in the order they last ran, as a chain: those before a line are the ones that ran since */
    vector<int> next(n + 1), before(n + 1);
    vector<char> seen(n);
    const int head = (int)n;
    next[head] = before[head] = head;
    for(int l : list) {
      if(seen[l]) {
        int k = 0, b = next[head];
        for(; b != l && k < FAR; b = next[b]) k++;
        if(b == l) for(b = next[head]; b != l; b = next[b]) apart[l * n + b]++;
        next[before[l]] = next[l]; before[next[l]] = before[l];
      }
      seen[l] = 1;
      next[l] = next[head]; before[next[head]] = l; next[head] = l; before[l] = head;
    }
  }
  for(size_t i = 0; i < n; i++) for(size_t j = 0; j < i; j++) apart[i * n + j] = apart[j * n + i] = apart[i * n + j] + apart[j * n + i];
  for(size_t i = 0; i < n; i++) for(size_t j = 0; j < n; j++) pieces[owner[i]].busy += apart[i * n + j];

  vector<int> ran, still, order, best;
  for(size_t p = 0; p < pieces.size(); p++) if(!pieces[p].lines.empty()) (pieces[p].fixed ? still : ran).push_back((int)p);
  printf("%zu lines ran, of %zu pieces\n", n, ran.size());
  std::mt19937 chance(1);
  vector<vector<int>> there(LINES);
  double cost[LINES];
  auto weigh = [&](int p) { /* what it would add at each place */
    std::fill(cost, cost + LINES, 0.0);
    for(int at = 0; at < LINES; at++) for(int b : there[at]) for(int a : pieces[p].lines) cost[(at - offset[a]) & (LINES - 1)] += apart[(size_t)b * n + a];
    return (int)(std::min_element(cost, cost + LINES) - cost);
  };
  auto put = [&](int p, int at) { pieces[p].place = at; for(int a : pieces[p].lines) there[(at + offset[a]) & (LINES - 1)].push_back(a); };
  auto lift = [&](int p) { for(int a : pieces[p].lines) { auto& t = there[(pieces[p].place + offset[a]) & (LINES - 1)]; t.erase(std::find(t.begin(), t.end(), a)); } };
  long least = -1;
  for(int turn = 0; turn < 4; turn++) {
    vector<double> key(pieces.size());
    for(int p : ran) key[p] = pieces[p].busy * (turn ? exp(std::uniform_real_distribution<>(-1, 1)(chance)) : 1);
    for(auto& t : there) t.clear();
    for(int p : still) put(p, pieces[p].at / 32 % LINES);
    order = ran;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return key[a] > key[b]; });
    for(int p : order) put(p, weigh(p));
    for(int round = 0; round < 25; round++) {
      double gained = 0;
      std::shuffle(order.begin(), order.end(), chance);
      for(int p : order) {
        lift(p);
        int at = weigh(p), was = pieces[p].place;
        if(cost[at] < cost[was]) gained += cost[was] - cost[at]; else at = was;
        put(p, at);
      }
      if(gained < 50) break;
    }
    long m = misses([&](int l) { return (pieces[owner[l]].place + offset[l]) % LINES; }, "placed");
    if(least < 0 || m < least) { least = m; best.clear(); for(int p : ran) best.push_back(pieces[p].place); }
  }
  /* Pieces for which one place is nearly as good as another get none: they fill what is left between the others. As many
   * as together, placed blindly, would add one miss in a hundred. */
  for(auto& t : there) t.clear();
  for(int p : still) put(p, pieces[p].at / 32 % LINES);
  for(size_t i = 0; i < ran.size(); i++) put(ran[i], best[i]);
  vector<std::pair<double, size_t>> matters;
  for(size_t i = 0; i < ran.size(); i++) {
    lift(ran[i]);
    weigh(ran[i]);
    double all = 0;
    for(double c : cost) all += c;
    matters.push_back({all / LINES - cost[best[i]], i});
    put(ran[i], best[i]);
  }
  std::sort(matters.begin(), matters.end());
  double spent = 0;
  size_t loose = 0;
  while(loose < matters.size() && (spent += std::max(0.0, matters[loose].first)) < least / 100.0) best[matters[loose++].second] = -1;
  printf("%zu pieces need a place\n", ran.size() - loose);
  f = fopen(argv[2], "w");
  for(size_t i = 0; i < ran.size(); i++) if(best[i] >= 0) fprintf(f, "%x %d\n", pieces[ran[i]].at, best[i]);
  fclose(f);
}
