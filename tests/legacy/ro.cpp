
#include <vector>
#include <algorithm>
#include <cstdio>
struct Item{int x,y,w,h;const char*n;};
static std::vector<Item*> g_items;
static std::vector<Item*> ItemsInReadingOrder() {
    std::vector<Item*> v = g_items;
    std::sort(v.begin(), v.end(), [](Item* a, Item* b) { return a->y != b->y ? a->y < b->y : a->x < b->x; });
    std::vector<Item*> out;
    size_t i = 0;
    while (i < v.size()) {
        int rowBottom = v[i]->y + v[i]->h;
        size_t j = i + 1;
        while (j < v.size() && v[j]->y + v[j]->h / 2 < rowBottom) { rowBottom = std::max(rowBottom, v[j]->y + v[j]->h); ++j; }
        std::sort(v.begin() + i, v.begin() + j, [](Item* a, Item* b) { return a->x < b->x; });
        out.insert(out.end(), v.begin() + i, v.begin() + j);
        i = j;
    }
    return out;
}

int main(){
  // arranged board: row1 has 3 items with different heights (vertically centered), row2 has 2
  Item a{700,40,300,200,"C"},b{20,10,400,260,"A"},c{440,60,240,160,"B"},d{300,300,500,300,"E"},e{20,320,260,260,"D"};
  g_items={&a,&b,&c,&d,&e};
  auto v=ItemsInReadingOrder(); for(size_t i=0;i<v.size();i++) printf("%s=joycg%03d ",v[i]->n,(int)i+1); printf("\n");
}
