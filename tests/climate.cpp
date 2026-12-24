#include "dashboard.hpp"
#include <cassert>
inline string tr(string es,string,string=""){return es;}
#include "actions.hpp"
int main() {
 Entity e{"climate.living","A/C","cool","°C"};
 e.attrs={{"supported_features",1|8|16|32|512},{"temperature",22.5},{"min_temp",16},{"max_temp",30},{"target_temp_step",0.5},
 {"hvac_modes",{"off","cool","heat"}},{"fan_modes",{"auto","low","high"}},{"preset_modes",{"eco"}},{"swing_modes",{"on","off"}},{"swing_horizontal_modes",{"on","off"}}};
 auto a=actions(e);
 assert(a.size()==12 && a.front().field=="temperature" && a.front().step==0.5);
 assert(a[1].service=="set_hvac_mode" && a[4].service=="set_fan_mode");
 assert(a[7].service=="set_preset_mode" && a[8].service=="set_swing_mode" && a[10].service=="set_swing_horizontal_mode");
 e.attrs["supported_features"]=0; assert(actions(e).size()==3);
 e.state="unavailable";assert(actions(e).empty());
 Dashboard d; d.all={e,{"person.a","Alex","home",""},{"light.a","Lamp","on",""},{"light.b","Bedroom","off",""}};
 d.all[2].area="Living";d.all[3].area="Bedroom";
 assert(summaryEntries(d.all,0).size()==1 && summaryEntries(d.all,1).size()==1 && summaryEntries(d.all,2).size()==2);
 assert(d.roomGroups().size()==3);
}
