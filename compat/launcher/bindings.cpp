/**
 * Действия для поддерживаемых игр. В таблице сохраняются только разрешённые
 * назначения, движения стика и кнопки имеют одинаковый смысл у обеих марок.
 */
#include "bindings.hpp"
#include <algorithm>

namespace rse {
const wchar_t* padName(int index,bool sony) {
    static constexpr const wchar_t* names[][2]={
        {L"—",L"—"},{L"LS ↑",L"L ↑"},{L"LS ↓",L"L ↓"},{L"LS ←",L"L ←"},{L"LS →",L"L →"},
        {L"A",L"×  Cross"},{L"B",L"○  Circle"},{L"X",L"□  Square"},{L"Y",L"△  Triangle"},
        {L"LB",L"L1"},{L"RB",L"R1"},{L"LT",L"L2"},{L"RT",L"R2"},{L"LS click",L"L3"},{L"RS click",L"R3"},
        {L"D-pad ↑",L"D-pad ↑"},{L"D-pad ↓",L"D-pad ↓"},{L"D-pad ←",L"D-pad ←"},{L"D-pad →",L"D-pad →"},
        {L"View",L"Share"},{L"Menu",L"Options"}};
    static_assert(std::size(names)==Count);
    return names[index>=0 && index<Count?index:0][sony];
}

Layout defaults(const std::wstring& id) {
    Layout p;
    auto add=[&](const wchar_t* name,const char* cmd,const wchar_t* key,int button,bool fixed=false){
        p.rows.push_back({name,cmd,key,{button,button},fixed});
    };
    bool doom=id==L"doom", q1=id==L"quake", q2=id==L"quake2", q3=id==L"quake3", ut=id==L"ut99";
    if(!doom && !q1 && !q2 && !q3 && !ut) {
        add(L"Pan up","panUp",L"W",Up);
        add(L"Pan down","panDown",L"S",Down);
        add(L"Pan left","panLeft",L"A",Left);
        add(L"Pan right","panRight",L"D",Right);
        add(L"Left click","primary",L"Mouse 1",South,true);
        add(L"Right click","secondary",L"Mouse 2",East,true);
        add(L"Scroll up","wheelUp",L"Wheel ↑",RB,true);
        add(L"Scroll down","wheelDown",L"Wheel ↓",LB,true);
        return p;
    }
    add(L"Forward",ut?"MoveForward":"+forward",L"W",Up);
    add(L"Back",ut?"MoveBackward":"+back",L"S",Down);
    add(L"Strafe left",ut?"StrafeLeft":"+moveleft",L"A",Left);
    add(L"Strafe right",ut?"StrafeRight":"+moveright",L"D",Right);
    add(L"Fire",ut?"Fire":"+attack",L"Mouse 1",RT);
    add(q3?L"Zoom":q1?L"Jump (alt)":q2?L"Use item (alt)":L"Alternate fire",
        ut?"AltFire":q1?"+jump":q2?"invuse":q3?"+zoom":"+altattack",L"Mouse 2",LT);
    add(L"Jump",ut?"Jump":(q1||doom)?"+jump":"+moveup",L"Space",South);
    if(!q1) add(L"Crouch",ut?"Duck":doom?"+crouch":"+movedown",L"Ctrl",East);
    if(!ut && !q1) add(L"Use",doom?"+use":q2?"invuse":"+button2",L"E",West);
    add(L"Walk",ut?"Walking":"+speed",L"Shift",LS);
    add(L"Previous weapon",ut?"PrevWeapon":q1?"impulse 12":"weapprev",L"Wheel ↑",LB);
    add(L"Next weapon",ut?"NextWeapon":q1?"impulse 10":"weapnext",L"Wheel ↓",RB);
    return p;
}

std::vector<std::wstring> keys(const Binding& row) {
    if(row.fixed) return {row.key};
    std::vector<std::wstring> result;
    for(wchar_t c=L'A';c<=L'Z';++c) result.emplace_back(1,c);
    if(row.command.starts_with("pan")) return result;
    for(wchar_t c=L'0';c<=L'9';++c) result.emplace_back(1,c);
    result.insert(result.end(),{L"Space",L"Ctrl",L"Shift",L"Alt",L"Tab",L"Enter",L"Mouse 1",L"Mouse 2",L"Mouse 3"});
    if(row.command=="PrevWeapon" || row.command=="NextWeapon" || row.command.starts_with("weap") ||
       row.command.starts_with("impulse")) result.insert(result.end(),{L"Wheel ↑",L"Wheel ↓"});
    return result;
}

bool assign(Layout& p,size_t row,int col,int value) {
    if(row>=p.rows.size() || col<0 || col>2 || value<0) return false;
    auto& edited=p.rows[row];
    if(col) {
        if(value>=Count) return false;
        if(value) for(auto& other:p.rows) if(&other!=&edited && other.pad[col-1]==value)
            other.pad[col-1]=edited.pad[col-1];
        edited.pad[col-1]=value;
    } else {
        auto list=keys(edited);
        if(edited.fixed || size_t(value)>=list.size()) return false;
        for(auto& other:p.rows) if(&other!=&edited && other.key==list[value]) {
            auto allowed=keys(other);
            if(other.fixed || std::find(allowed.begin(),allowed.end(),edited.key)==allowed.end()) return false;
            other.key=edited.key;
        }
        edited.key=list[value];
    }
    return true;
}

bool addLayout(std::vector<Layout>& layouts,Layout layout,std::wstring name) {
    auto start=name.find_first_not_of(L" \t");
    if(start==std::wstring::npos || layouts.size()>=32) return false;
    name=name.substr(start,name.find_last_not_of(L" \t")-start+1);
    if(name.size()>40 || name.find_first_of(L"\r\n")!=std::wstring::npos) return false;
    for(auto& existing:layouts) if(!_wcsicmp(existing.name.c_str(),name.c_str())) return false;
    layout.name=std::move(name);
    layouts.push_back(std::move(layout));
    return true;
}
}
