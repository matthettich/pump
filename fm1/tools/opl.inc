// OPL on the FM-1: pump PHASE's settings for its PC CARD 2-OP engine, and PHASE's presets for it with more of its kind.
static std::vector<ParamSpec> oplParams()
{
  using namespace phase;static const char*const ALGO[]={"FM","Add"};
  static const char*const RATIO[]={"x 1/2","x 1","x 2","x 3","x 4","x 5","x 6","x 7","x 8","x 9","x 10","x 10","x 12","x 12","x 15","x 15"};
  std::vector<ParamSpec> v;
  for(int i=0;i<op(2,0);i++){ParamSpec p=params()[(size_t)i];
    if(i==kEngine||i==kChip)continue;
    if(i==kAlgo){p.max=1;p.choices=ALGO;}
    if(i==kVoices)p.max=p.def=8;
    if(i==op(0,kOpRatio)||i==op(1,kOpRatio)){p.max=15;p.choices=RATIO;}
    v.push_back(p);}
  return v;
}
static std::vector<Preset> oplPresets()
{
  std::vector<Preset> r;static std::vector<std::string> names;
  struct O{float wave,ratio,level,a,d,s,rel,vel;};
  auto add=[&](const char*n,O m,O c,std::vector<PresetValue> more){
    static const char*const F[2][8]={{"op1_wave","op1_ratio","op1_level","op1_attack","op1_decay","op1_sustain","op1_release","op1_velocity"},{"op2_wave","op2_ratio","op2_level","op2_attack","op2_decay","op2_sustain","op2_release","op2_velocity"}};
    const float*q[2]={&m.wave,&c.wave};for(int k=0;k<2;k++)for(int i=0;i<8;i++)more.push_back({F[k][i],q[k][i]});r.push_back({n,more,"OPL"});};
  enum{SINE,HALF,ABS,QUARTER,ALT,CAMEL,SQUARE,SAW};
  //                    wave ratio level attack decay sustain release velocity: operator 1, then 2
  add("Default",        {SINE,1,74,1,900,40,300,50},    {SINE,1,99,1,2500,70,300,30},   {{"feedback",3}});
  for(auto&p:phase::presets()){bool pc=false;for(auto&x:p.values)pc|=!strcmp(x.symbol,"engine")&&(int)x.value==phase::kPc2;if(pc)r.push_back(p);}
  add("Tine piano",     {SINE,14,58,1,500,0,300,80},    {SINE,1,99,1,3500,20,400,40},   {{"feedback",0},{"lfo_am",25},{"lfo_rate",4.5f},{"op2_am",1}});
  add("Clavinet",       {QUARTER,1,84,1,1400,20,90,60}, {HALF,1,99,1,1500,25,90,40},    {{"feedback",5}});
  add("Harpsichord",    {HALF,3,82,1,3000,0,200,20},    {CAMEL,1,99,1,2600,0,220,20},   {{"feedback",3}});
  add("Marimba",        {SINE,4,70,1,160,0,120,80},     {SINE,1,99,1,900,0,400,50},     {{"feedback",0}});
  add("Music box",      {SINE,5,62,1,500,0,500,60},     {SINE,2,99,1,2400,0,1200,40},   {{"feedback",0}});
  add("Tubular bells",  {SINE,3,80,1,5000,0,3000,50},   {SINE,1,99,1,6500,0,3500,30},   {{"feedback",1},{"op1_fine",17}});
  add("Card brass",     {SINE,1,80,45,700,75,180,50},   {SINE,1,99,25,700,90,200,30},   {{"feedback",6},{"lfo_pm",7},{"lfo_rate",5.5f}});
  add("Card strings",   {SINE,1,68,350,3000,80,700,20}, {ABS,1,99,220,3000,90,800,20},  {{"feedback",4},{"lfo_pm",12},{"lfo_rate",5},{"op1_detune",7},{"tone",80}});
  add("Flute",          {SINE,1,58,60,600,60,150,40},   {SINE,1,99,70,900,92,180,30},   {{"feedback",1},{"lfo_pm",14},{"lfo_rate",5.2f},{"lfo_am",20},{"op2_am",1}});
  add("Pipe organ",     {CAMEL,1,88,25,500,100,150,0},  {ABS,0,95,20,500,100,150,0},    {{"algorithm",1},{"feedback",0},{"op1_detune",5}});
  add("Chip lead",      {SINE,1,0,1,300,100,60,0},      {SQUARE,1,99,1,400,90,80,20},   {{"feedback",0},{"voice_mode",2},{"glide",35},{"lfo_pm",18},{"lfo_rate",6}});
  add("Overdriven",     {ABS,1,90,1,3000,85,120,20},    {SINE,1,99,1,3000,90,120,20},   {{"feedback",7},{"transpose",-12},{"tone",75}});
  add("Alternating pad",{ALT,1,84,700,3000,85,1500,20}, {ABS,1,92,500,3000,90,1400,20}, {{"algorithm",1},{"feedback",3},{"op1_detune",-6},{"op2_detune",6},{"tone",70}});
  add("Glass pad",      {QUARTER,9,56,900,4000,60,1800,30},{SINE,1,99,300,4000,85,1600,20},{{"feedback",2},{"lfo_am",35},{"lfo_rate",0.7f},{"op1_am",1}});
  add("Slap bass",      {SINE,1,88,1,420,20,80,80},     {SINE,1,99,1,1600,35,90,40},    {{"feedback",6},{"transpose",-12},{"voice_mode",1}});
  add("Growl bass",     {SAW,0,86,30,1200,60,120,40},   {SINE,1,99,1,2000,80,110,20},   {{"feedback",5},{"transpose",-12},{"voice_mode",2},{"glide",50},{"lfo_am",60},{"lfo_rate",5},{"op1_am",1}});
  add("Game laser",     {SINE,3,84,1,900,30,120,20},    {SINE,1,99,1,900,20,160,20},    {{"feedback",6},{"pitch_env",40},{"pitch_decay",140}});
  add("Card tom",       {SINE,1,76,1,160,0,120,60},     {SINE,1,99,1,900,0,500,60},     {{"feedback",5},{"pitch_env",14},{"pitch_decay",70},{"transpose",-12}});
  add("Tin can",        {SQUARE,14,82,1,1400,0,600,50}, {SINE,2,99,1,1300,0,600,50},    {{"feedback",7},{"op1_fine",37}});
  return r;
}
