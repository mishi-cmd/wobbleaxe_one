#pragma once
const Colour ink(0xfff2f2ee), dim(0xff85858c), acid(0xffc6ff00), dark(0xff0c0c0f), line(0xff2a2a31);
static const Colour pageCol[]={acid,Colour(0xffff4d2e),Colour(0xff28d7ff),Colour(0xffd65bff)};

struct Flat : LookAndFeel_V4 {
 Flat(){ setColour(ComboBox::backgroundColourId,Colour(0xff16161b)); setColour(ComboBox::outlineColourId,line); setColour(ComboBox::textColourId,ink);
  setColour(PopupMenu::backgroundColourId,Colour(0xff16161b)); }
 void drawRotarySlider(Graphics& g,int x,int y,int w,int h,float pos,float a0,float a1,Slider& s) override {
  const float cx=x+w*0.5f, cy=y+h*0.5f, r=jmin(w,h)*0.5f-8, a=a0+pos*(a1-a0), th=r>60? 14.0f:6.0f;
  Path bg,fg; bg.addCentredArc(cx,cy,r,r,0,a0,a1,true); fg.addCentredArc(cx,cy,r,r,0,a0,a,true);
  g.setColour(line); g.strokePath(bg,PathStrokeType(th)); g.setColour(s.findColour(Slider::rotarySliderFillColourId)); g.strokePath(fg,PathStrokeType(th));
  g.setColour(ink); g.drawLine(Line<float>(Point<float>(cx,cy).getPointOnCircumference(r*0.45f,a),Point<float>(cx,cy).getPointOnCircumference(r-th,a)),r>60? 6.0f:3.0f); }
 void drawButtonBackground(Graphics& g,Button& b,const Colour&,bool over,bool) override {
  auto r=b.getLocalBounds().toFloat().reduced(1); const bool on=b.getToggleState(); const Colour c=b.findColour(TextButton::buttonOnColourId);
  g.setColour(on? c : Colour(over? 0xff202027:0xff141418)); g.fillRoundedRectangle(r,4); g.setColour(on? c:line); g.drawRoundedRectangle(r,4,1); }
};

class Editor : public AudioProcessorEditor, private Timer {
public:
 explicit Editor(WobbleAxe& a):AudioProcessorEditor(a),p(a){ setLookAndFeel(&flat);
  for(int i=0;i<NP;++i){ Component* c;
    if(ps[i].choices){ auto* b=new ComboBox(); b->addItemList(StringArray::fromTokens(ps[i].choices,"|",""),1); ctl.add(b); c=b; addChildComponent(b);
      ca.add(new AudioProcessorValueTreeState::ComboBoxAttachment(a.params,ps[i].id,*b)); }
    else { auto* s=new Slider(Slider::RotaryVerticalDrag,Slider::NoTextBox); s->setColour(Slider::rotarySliderFillColourId,pageCol[jmax(0,ps[i].page)]); ctl.add(s); c=s; addChildComponent(s);
      sa.add(new AudioProcessorValueTreeState::SliderAttachment(a.params,ps[i].id,*s)); }
    c->setWantsKeyboardFocus(false); }
  const char* tabs[]={"DUBSTEP","DISTORTION","DELAY","PSYCHEDELIC"};
  for(int i=0;i<4;++i){ auto* b=tab.add(new TextButton(tabs[i])); addAndMakeVisible(b); b->setColour(TextButton::buttonOnColourId,pageCol[i]);
    b->setColour(TextButton::textColourOnId,dark); b->setColour(TextButton::textColourOffId,pageCol[i]); b->onClick=[this,i]{ show(i); }; }
  for(int i=0;i<6;++i){ auto* b=pre.add(new TextButton(presetNames[i])); addAndMakeVisible(b); b->setColour(TextButton::buttonOnColourId,acid);
    b->onClick=[this,i]{ p.preset(i); show(i<4? 0 : i==4? 1:3); }; }
  for(auto* c:getChildren()) c->setWantsKeyboardFocus(false);
  setSize(960,560); show(0); startTimerHz(30); }
 ~Editor() override { setLookAndFeel(nullptr); }
 void show(int pg){ page=pg; int k=0;
  for(int i=0;i<NP;++i){ if(ps[i].page<0) continue; const bool on=ps[i].page==pg; ctl[i]->setVisible(on); if(!on) continue;
    const int x=430+(k%3)*170, y=188+(k/3)*118; if(ps[i].choices) ctl[i]->setBounds(x+10,y+26,140,32); else ctl[i]->setBounds(x+40,y,80,80); ++k; }
  for(int i=0;i<4;++i) tab[i]->setToggleState(i==pg,dontSendNotification); repaint(); }
 void resized() override { ctl[0]->setVisible(true); ctl[0]->setBounds(95,185,220,220); ctl[1]->setVisible(true); ctl[1]->setBounds(170,452,70,70);
  for(int i=0;i<6;++i) pre[i]->setBounds(30+i*151,70,145,38); for(int i=0;i<4;++i) tab[i]->setBounds(430+i*127,130,121,34); }
 void txt(Graphics& g,const String& s,int x,int y,int w,float size,Colour c,Justification j=Justification::centred){ g.setColour(c); g.setFont(Font(size,Font::bold)); g.drawText(s,x,y,w,(int)size+6,j); }
 void paint(Graphics& g) override { g.fillAll(dark);
  txt(g,"WOBBLE",30,22,200,30,ink,Justification::left); txt(g,"AXE",180,22,100,30,acid,Justification::left); txt(g,"guitar  >  dubstep",650,30,280,13,dim,Justification::right);
  // живое кольцо: колеблется в такт
  const float pulse=p.lfoView; for(int k=0;k<72;++k){ const float a=k*MathConstants<float>::twoPi/72, len=4+14*pulse*std::abs(std::sin(a*3+phase));
    Point<float> c(205,295); g.setColour(acid.withAlpha(0.25f+0.7f*pulse)); g.drawLine(Line<float>(c.getPointOnCircumference(112,a),c.getPointOnCircumference(112+len,a)),3); }
  txt(g,"DROP",105,420,200,24,acid); const float f=p.noteHz; txt(g,f>0? MidiMessage::getMidiNoteName(roundToInt(69+12*std::log2(f/440)),true,true,4) : String("-"),155,285,100,20,dim);
  txt(g,"Volume",150,524,110,12,dim);
  g.setColour(line); g.fillRect(410,130,1,400); g.setColour(pageCol[page]); g.fillRect(430,170,502,2);
  int k=0; for(int i=2;i<NP;++i){ if(ps[i].page!=page) continue; txt(g,ps[i].name,430+(k%3)*170,188+(k/3)*118+84,160,13,ink); ++k; } }
private:
 void timerCallback() override { phase+=0.15f; repaint(30,130,370,300); }
 WobbleAxe& p; Flat flat; int page=0; float phase=0; OwnedArray<Component> ctl; OwnedArray<TextButton> tab, pre;
 OwnedArray<AudioProcessorValueTreeState::SliderAttachment> sa; OwnedArray<AudioProcessorValueTreeState::ComboBoxAttachment> ca;
};
