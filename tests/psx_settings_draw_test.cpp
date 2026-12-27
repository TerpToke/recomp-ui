/* Render the production Settings drawer into CPU-only ImGui frames. No SDL
 * window, GL context, game, focus or operating-system input is created. */
#include "../src/common/backends/imgui/launcher_imgui.cpp"
#include "../src/third_party/imgui/imgui_internal.h"
#include "player_settings.h"
#include "launcher_profile.h"
#include <fstream>
#include <map>
#include <set>
#include <cassert>
#include "../src/third_party/stb_image_write.h"
#include <filesystem>
static void probe_fail(const char* condition,int line) {
    std::fprintf(stderr,"FAIL Settings drawer line%d: %s\n",line,condition);std::exit(1);
}
#undef assert
#define assert(value) ((value)?(void)0:probe_fail(#value,__LINE__))

static std::set<std::string> visited_general,visited_display,visited_pgxp,visited_packages;
// The provider pages of psx.runtime.settings, as the runtime lists them.
static const char* const page_ids[]={"general","display","pgxp"};
static const char* const page_names[]={"General","Display","PGXP"};
static int page_index(const char* id){for(int i=0;i<3;++i)if(!strcmp(id,page_ids[i]))return i;return -1;}
// The fixture adds 6 General rows and 1 Display row of its own (see option()).
static const int page_own[]={6,1,0};
static const char* packages[]={"psx.enhancement.crt-filter","psx.enhancement.image-filtering",
 "psx.enhancement.internal-resolution","psx.enhancement.pgxp","psx.enhancement.enhanced-audio","psx.feature.rewind"};
static int features(void*) { return 9; }
static int feature(void*,int index,RecompLauncherCModFeature* out) {
    if(index<0 || index>=9)return 0;
    *out={};out->enabled=1;
    if(index<3) {
        std::snprintf(out->package_id,sizeof out->package_id,"psx.runtime.settings");
        std::snprintf(out->id,sizeof out->id,"%s",page_ids[index]);
        std::snprintf(out->group,sizeof out->group,"%s",page_names[index]);
        std::snprintf(out->name,sizeof out->name,"%s preferences",page_names[index]);
        for(const auto& spec:PSXRecompV4::kExtraPlayerSettings)out->option_count+=!strcmp(spec.page,out->group);
        out->option_count+=page_own[index];
    } else {
        std::snprintf(out->package_id,sizeof out->package_id,"%s",packages[index-3]);
        std::snprintf(out->id,sizeof out->id,"feature");
        std::snprintf(out->name,sizeof out->name,"%s",packages[index-3]);out->option_count=1;
    }
    return 1;
}
static int option(void*,const char* package,const char* group,int index,RecompLauncherCModOption* out) {
    *out={};out->type=RECOMP_MOD_OPTION_TEXT;
    if(strcmp(package,"psx.runtime.settings")) {
        if(index)return 0;
        visited_packages.insert(package);
        std::snprintf(out->id,sizeof out->id,"preserved-option");
        std::snprintf(out->label,sizeof out->label,"Preserved graphics/audio preference");
        std::snprintf(out->value,sizeof out->value,"saved-value");return 1;
    }
    const int page_at=page_index(group);
    if(page_at<0)return 0;
    const char* page=page_names[page_at];
    const PSXRecompV4::PlayerSettingSpec* found=nullptr;
    for(const auto& spec:PSXRecompV4::kExtraPlayerSettings)if(!strcmp(spec.page,page) && index--==0)found=&spec;
    std::string id;
    if(found){
        id=PSXRecompV4::player_setting_id(*found);std::snprintf(out->label,sizeof out->label,"%s",found->label);
        // The runtime reports a spec's heading (or its page) as the option's group.
        std::snprintf(out->group,sizeof out->group,"%s",PSXRecompV4::player_setting_heading(*found));
    }
    else {
        static const char* general[]={"video.fast_boot","video.bios_hle","video.low_latency_input","memcard.dir","controller.mouse_sensitivity","controller.mouse_capture"};
        // The loop decremented once for every matching spec.
        if(!strcmp(page,"General")) {const int extra=index;if(extra<0 || extra>=6)return 0;id=general[extra];}
        else if(!strcmp(page,"Display")) {if(index!=0)return 0;id="video.fov_scale";}
        else return 0;
        std::snprintf(out->label,sizeof out->label,"%s",id.c_str());
    }
    std::snprintf(out->id,sizeof out->id,"%s",id.c_str());
    std::snprintf(out->value,sizeof out->value,"saved-value");
    (page_at==0?visited_general:page_at==1?visited_display:visited_pgxp).insert(id);
    return 1;
}
static int enable(void*,const char*,const char*,int){return 1;}
static int set(void*,const char*,const char*,const char*,const char*){return 1;}

static float probe_width=1280,probe_height=720;
static void frame(LauncherModel& model,const LauncherTheme& theme,bool draw=true) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(ImVec2(probe_width,probe_height));
    ImGui::Begin("settings-probe",nullptr,ImGuiWindowFlags_NoSavedSettings);
    if(draw)draw_settings(&model,theme);
    ImGui::End();ImGui::Render();
}
// Rasterize the actual ImGui draw lists into an SDL software surface. No SDL
// window, OS input, OpenGL context or desktop capture exists in this path.
static void capture(const std::filesystem::path& path,float dpi) {
    auto* data=ImGui::GetDrawData();
    SDL_Surface* surface=SDL_CreateSurface((int)(probe_width*dpi),(int)(probe_height*dpi),SDL_PIXELFORMAT_RGBA32);
    assert(surface); SDL_Renderer* renderer=SDL_CreateSoftwareRenderer(surface); assert(renderer);
    unsigned char* atlas; int w,h; ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&atlas,&w,&h);
    SDL_Surface* font_surface=SDL_CreateSurfaceFrom(w,h,SDL_PIXELFORMAT_RGBA32,atlas,w*4);
    SDL_Texture* texture=SDL_CreateTextureFromSurface(renderer,font_surface); assert(texture);
    SDL_SetTextureBlendMode(texture,SDL_BLENDMODE_BLEND);
    SDL_SetRenderScale(renderer,dpi,dpi);
    SDL_SetRenderDrawColor(renderer,10,13,20,255); SDL_RenderClear(renderer);
    for (int n=0;n<data->CmdListsCount;++n) {
        const auto* list=data->CmdLists[n]; std::vector<SDL_Vertex> vertices;
        for (const auto& v:list->VtxBuffer) {
            const auto c=ImGui::ColorConvertU32ToFloat4(v.col);
            vertices.push_back({{v.pos.x,v.pos.y},{c.x,c.y,c.z,c.w},{v.uv.x,v.uv.y}});
        }
        for (const auto& cmd:list->CmdBuffer) {
            if (cmd.UserCallback) continue;
            SDL_Rect clip{(int)cmd.ClipRect.x,(int)cmd.ClipRect.y,(int)(cmd.ClipRect.z-cmd.ClipRect.x),(int)(cmd.ClipRect.w-cmd.ClipRect.y)};
            SDL_SetRenderClipRect(renderer,&clip);
            std::vector<int> indices;
            for (unsigned i=0;i<cmd.ElemCount;++i) indices.push_back(list->IdxBuffer[cmd.IdxOffset+i]+cmd.VtxOffset);
            assert(SDL_RenderGeometry(renderer,texture,vertices.data(),(int)vertices.size(),indices.data(),(int)indices.size()));
        }
    }
    SDL_RenderPresent(renderer);
    assert(stbi_write_png(path.u8string().c_str(),surface->w,surface->h,4,surface->pixels,surface->pitch));
    SDL_DestroyTexture(texture); SDL_DestroySurface(font_surface); SDL_DestroyRenderer(renderer); SDL_DestroySurface(surface);
}
// Where tab number `tab` of a page is, from the names of the tabs before it.
static ImVec2 tab_at(const char* nav_name,const std::vector<const char*>& names,int tab) {
    ImGuiWindow* nav=nullptr;
    for(auto* w:ImGui::GetCurrentContext()->Windows)
        if(w->Active && std::string(w->Name).find(nav_name)!=std::string::npos)nav=w;
    assert(nav);
    float x=0;
    for(int i=0;i<tab;++i)x+=ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize(),FLT_MAX,0,names[i]).x+px(28);
    return ImVec2(nav->DC.CursorStartPos.x+x+px(6),nav->DC.CursorStartPos.y+px(19));
}
// Opens one section by clicking its tab, the way a player does.
static void click_section(LauncherModel& model,const LauncherTheme& theme,int section) {
    std::vector<const char*> names;
    for(int i=0;i<section;++i)if(psx_section_shown(&model,i))names.push_back(kPsxSectionNames[i]);
    const ImVec2 at=tab_at("psx_settings_nav",names,(int)names.size());
    auto& io=ImGui::GetIO();
    io.AddMousePosEvent(at.x,at.y);frame(model,theme);
    io.AddMouseButtonEvent(0,true);frame(model,theme);
    io.AddMouseButtonEvent(0,false);frame(model,theme);frame(model,theme);
}
// The text of everything the Settings page draws, as a player would read it.
static std::string page_text(LauncherModel& model,const LauncherTheme& theme) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(ImVec2(probe_width,probe_height));
    ImGui::Begin("settings-probe",nullptr,ImGuiWindowFlags_NoSavedSettings);
    ImGui::LogToBuffer(9);draw_settings(&model,theme);
    const std::string text=ImGui::GetCurrentContext()->LogBuffer.c_str();ImGui::LogFinish();
    ImGui::End();ImGui::Render();
    return text;
}
static bool has(const std::string& text,const char* label){return text.find(label)!=std::string::npos;}
static void render_sections(LauncherModel& model,const LauncherTheme& theme,const char* folder) {
    std::filesystem::create_directories(folder);
    for (int width:{960,1280,1920}) for (float dpi:{1.f,2.f}) {
        probe_width=(float)width;probe_height=800;
        auto& io=ImGui::GetIO();io.DisplaySize=ImVec2(probe_width,probe_height);io.DisplayFramebufferScale=ImVec2(dpi,dpi);
        frame(model,theme);frame(model,theme);
        for (int section=0;section<PSX_SEC_COUNT;++section) {
            if (!psx_section_shown(&model,section)) continue;
            click_section(model,theme,section);
            for (int i=0;i<30;++i) frame(model,theme); // let the section fade in
            char file[96];std::snprintf(file,sizeof file,"%s-%d-%.0f.png",kPsxSectionNames[section],width,dpi*100);
            capture(std::filesystem::path(folder)/file,dpi);
        }
    }
}
// Every page's rows: one per runtime player setting on it, plus the fixture's own.
static size_t provider_controls() {
    size_t n=0;
    for(int i=0;i<3;++i) {
        n+=page_own[i];
        for(const auto& spec:PSXRecompV4::kExtraPlayerSettings)n+=!strcmp(spec.page,page_names[i]);
    }
    return n;
}
// A title's mod in the picture presets ([shell] best_mods), with real state.
static bool preset_mod_on=false;
static std::map<std::string,std::string> preset_values;
static int preset_features(void*){return 4;}
static int preset_feature(void* ctx,int index,RecompLauncherCModFeature* out){
    if(index<3)return feature(ctx,index,out);
    if(index!=3)return 0;
    *out={};out->enabled=preset_mod_on;
    std::snprintf(out->package_id,sizeof out->package_id,"a.title.fps");
    std::snprintf(out->id,sizeof out->id,"fps");std::snprintf(out->name,sizeof out->name,"60 FPS");
    return 1;
}
static int preset_option(void* ctx,const char* package,const char* group,int index,RecompLauncherCModOption* out){
    if(strcmp(package,"psx.runtime.settings") || !option(ctx,package,group,index,out))return 0;
    const auto found=preset_values.find(out->id);
    std::snprintf(out->value,sizeof out->value,"%s",found==preset_values.end()?"unset":found->second.c_str());
    return 1;
}
static int preset_enable(void*,const char* package,const char*,int on){
    assert(!strcmp(package,"a.title.fps"));preset_mod_on=on!=0;return 1;
}
static int preset_set(void*,const char*,const char*,const char* id,const char* value){preset_values[id]=value;return 1;}
static void preset_mods(LauncherModel& model,RecompLauncherCGameInfo& game){
    const char* ini="psx_settings_draw_test.ini";
    {std::ofstream out(ini);out<<"[shell]\nstyle = expedition\nbest_mods = a.title.fps\n";}
    launcher_theme_load_game_overrides(ini);std::remove(ini);
    assert(launcher_theme_game_best_mod("a.title.fps"));
    RecompLauncherCModProvider provider{};
    provider.feature_count=preset_features;provider.feature_get=preset_feature;provider.feature_option_get=preset_option;
    provider.feature_enable=preset_enable;provider.feature_set_option=preset_set;
    const auto* saved=model.mods;model.mods=&provider;game.mods=&provider;
    model.rom_present=true;model.verify.verdict=1; // presets wait for a verified disc
    std::snprintf(model.rom_full,sizeof model.rom_full,"disc.cue");
    assert(psx_current_preset(&model)==-1 && !preset_mod_on); // drawing or asking changes nothing
    assert(psx_apply_preset(&model,true) && preset_mod_on && psx_current_preset(&model)==1);
    // Best from before the title had the mod: every setting right, the mod off.
    bool best_but_mods=false;preset_mod_on=false;
    assert(psx_current_preset(&model,&best_but_mods)==-1 && best_but_mods && !preset_mod_on);
    assert(psx_apply_preset(&model,true) && preset_mod_on);
    assert(psx_apply_preset(&model,false) && !preset_mod_on);
    assert(psx_current_preset(&model,&best_but_mods)==0 && !best_but_mods);
    preset_mod_on=true;assert(psx_current_preset(&model)==-1); // Faithful with the mod on is neither
    model.mods=saved;game.mods=saved;
}
// A title's mod whose option sits under System ([shell] general_mods).
static bool home_mod_on=true;
static std::string home_value="old";
static int general_features(void*){return 10;}
static int general_feature(void* ctx,int index,RecompLauncherCModFeature* out){
    if(index<9)return feature(ctx,index,out);
    if(index!=9)return 0;
    *out={};out->enabled=home_mod_on;out->option_count=1;
    std::snprintf(out->package_id,sizeof out->package_id,"a.title.home");
    std::snprintf(out->id,sizeof out->id,"home");std::snprintf(out->name,sizeof out->name,"Two homes");
    return 1;
}
static int general_option(void* ctx,const char* package,const char* group,int index,RecompLauncherCModOption* out){
    if(strcmp(package,"a.title.home"))return option(ctx,package,group,index,out);
    if(index)return 0;
    *out={};out->type=RECOMP_MOD_OPTION_CHOICE;out->choice_count=2;
    std::snprintf(out->id,sizeof out->id,"where");std::snprintf(out->label,sizeof out->label,"Home between levels");
    std::snprintf(out->value,sizeof out->value,"%s",home_value.c_str());
    return 1;
}
static int general_choice(void*,const char*,const char*,const char*,int index,RecompLauncherCModChoice* out){
    if(index<0 || index>1)return 0;
    *out={};std::snprintf(out->value,sizeof out->value,"%s",index?"new":"old");
    std::snprintf(out->label,sizeof out->label,"%s",index?"The new room":"Only the old room (the original game)");
    return 1;
}
static void general_mods(LauncherModel& model,const LauncherTheme& theme,RecompLauncherCGameInfo& game){
    RecompLauncherCModProvider provider{};
    provider.feature_count=general_features;provider.feature_get=general_feature;provider.feature_option_get=general_option;
    provider.feature_choice_get=general_choice;provider.feature_enable=enable;provider.feature_set_option=set;
    const auto* saved=model.mods;model.mods=&provider;game.mods=&provider;
    frame(model,theme,false);frame(model,theme);
    click_section(model,theme,PSX_SEC_SYSTEM);
    // Nothing moves until the title asks.
    assert(!has(page_text(model,theme),"Home between levels"));
    const char* ini="psx_settings_draw_test.ini";
    {std::ofstream out(ini);out<<"[shell]\nstyle = expedition\ngeneral_mods = a.title.home\n";}
    launcher_theme_load_game_overrides(ini);std::remove(ini);
    std::string text=page_text(model,theme);
    assert(has(text,"Home between levels") && has(text,"Only the old room (the original game)"));
    assert(text.find("Home between levels")<text.find("Rewind"));
    assert(!launcher_settings_group("a.title.home")); // still on the Mods page
    home_value="new";assert(has(page_text(model,theme),"The new room"));
    home_mod_on=false;assert(has(page_text(model,theme),"Home between levels")); // greyed, not gone
    home_mod_on=true;home_value="old";
    click_section(model,theme,PSX_SEC_DISPLAY);assert(!has(page_text(model,theme),"Home between levels"));
    if (const char* folder=std::getenv("RUI_LAYOUT_CAPTURE_DIR"))
        render_sections(model,theme,(std::string(folder)+"/general-mods").c_str());
    model.mods=saved;game.mods=saved;
}
// A title leaves out the host settings it has no use for ([shell] hide_settings).
static void hidden_settings(LauncherModel& model,const LauncherTheme& theme){
    click_section(model,theme,PSX_SEC_AUDIO);
    assert(has(page_text(model,theme),"Audio buffer"));
    const char* ini="psx_settings_draw_test.ini";
    {std::ofstream out(ini);out<<"[shell]\nstyle = expedition\nhide_settings = controller.mouse_capture, audio.buffer_ms\n";}
    launcher_theme_load_game_overrides(ini);std::remove(ini);
    const std::string text=page_text(model,theme);
    assert(!has(text,"Audio buffer") && has(text,"Enhanced audio"));
}
// The search covers every tab's rows, and a result opens the tab it is on.
static void search(LauncherModel& model,const LauncherTheme& theme){
    frame(model,theme);frame(model,theme);
    click_section(model,theme,PSX_SEC_DISPLAY);
    std::snprintf(g_psx_search,sizeof g_psx_search,"DITHER");
    std::string text=page_text(model,theme);
    assert(has(text,"Dithering") && has(text,"Graphics > Picture") && !has(text,"Advanced > "));
    std::snprintf(g_psx_search,sizeof g_psx_search,"no such thing");
    assert(has(page_text(model,theme),"No setting by that name."));
    // Rows recomp-ui draws itself are found too.
    std::snprintf(g_psx_search,sizeof g_psx_search,"bios file");
    assert(has(page_text(model,theme),"Advanced > Console"));
    std::snprintf(g_psx_search,sizeof g_psx_search,"pgxp tuning");
    assert(has(page_text(model,theme),"Tolerance"));
    std::snprintf(g_psx_search,sizeof g_psx_search,"hotkeys");
    assert(has(page_text(model,theme),"Controls > While you play"));
    g_psx_search[0]=0;
    assert(has(page_text(model,theme),"Fullscreen"));
}
// The Mods page: the Settings layout, a tab per group, tools and Manage last.
static bool mods_on[3]={true,false,false};
static int mods_features(void*){return 12;}
static int mods_feature(void* ctx,int index,RecompLauncherCModFeature* out){
    if(index<9)return feature(ctx,index,out);
    if(index>=12)return 0;
    static const char* names[]={"Input log","Two homes","Big heads"};
    static const char* groups[]={"Diagnostics","Extras","Extras"};
    const int i=index-9;
    *out={};out->enabled=mods_on[i];out->option_count=i==1;
    std::snprintf(out->package_id,sizeof out->package_id,"a.title.mod%d",i);
    std::snprintf(out->id,sizeof out->id,"mod%d",i);std::snprintf(out->name,sizeof out->name,"%s",names[i]);
    std::snprintf(out->group,sizeof out->group,"%s",groups[i]);
    std::snprintf(out->description,sizeof out->description,"What mod %d does.",i);
    return 1;
}
static int mods_option(void* ctx,const char* package,const char* group,int index,RecompLauncherCModOption* out){
    if(strcmp(package,"a.title.mod1"))return option(ctx,package,group,index,out);
    return general_option(ctx,"a.title.home",group,index,out);
}
static int mods_enable(void*,const char* package,const char*,int on){mods_on[package[11]-'0']=on!=0;return 1;}
static int mods_packages(void*){return 1;}
static int mods_package(void*,int index,RecompLauncherCModPackage* out){
    if(index)return 0;
    *out={};std::snprintf(out->id,sizeof out->id,"a.title.mod1");
    std::snprintf(out->name,sizeof out->name,"Two homes");std::snprintf(out->version,sizeof out->version,"3.2.1");
    return 1;
}
static std::string mods_text(LauncherModel& model,const LauncherTheme& theme,ImVec2 click=ImVec2(-1,-1)){
    auto& io=ImGui::GetIO();std::string text;
    for(int step=0;step<4;++step){
        if(click.x>=0){
            io.AddMousePosEvent(click.x,click.y);
            if(step==1 || step==2)io.AddMouseButtonEvent(0,step==1);
        }
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(ImVec2(probe_width,probe_height));
        ImGui::Begin("mods-probe",nullptr,ImGuiWindowFlags_NoSavedSettings);
        ImGui::LogToBuffer(9);draw_mods(&model,theme);
        text=ImGui::GetCurrentContext()->LogBuffer.c_str();ImGui::LogFinish();
        ImGui::End();ImGui::Render();
    }
    return text;
}
static ImVec2 mods_entry(int tab){ return tab_at("psx_mods_nav",{"Extras","Diagnostics","Manage"},tab); }
static void mods_page(LauncherModel& model,const LauncherTheme& theme,RecompLauncherCGameInfo& game){
    RecompLauncherCModProvider provider{};
    provider.feature_count=mods_features;provider.feature_get=mods_feature;provider.feature_option_get=mods_option;
    provider.feature_choice_get=general_choice;provider.feature_enable=mods_enable;provider.feature_set_option=set;
    provider.package_count=mods_packages;provider.package_get=mods_package;
    const auto* saved=model.mods;model.mods=&provider;game.mods=&provider;
    // Opens on the first group that is not a tool; built-in settings stay out.
    std::string text=mods_text(model,theme);
    for(const char* label:{"Big heads","What mod 2 does.","Two homes","Home between levels"})assert(has(text,label));
    for(const char* label:{"Input log","3.2.1","psx.enhancement"})assert(!has(text,label));
    text=mods_text(model,theme,mods_entry(1));
    assert(has(text,"Input log") && !has(text,"Two homes"));
    text=mods_text(model,theme,mods_entry(2));
    assert(has(text,"Disable all") && has(text,"3.2.1") && !has(text,"Input log"));
    // A search looks through every group.
    std::snprintf(model.mod_search,sizeof model.mod_search,"mod 0 does");
    text=mods_text(model,theme,mods_entry(0));
    assert(has(text,"Input log") && !has(text,"Big heads"));
    model.mod_search[0]=0;
    assert(mods_on[0] && !mods_on[1] && !mods_on[2]); // looking around changes nothing
    model.mods=saved;game.mods=saved;
}
// The card beside the rows: it follows the pointer until a row is clicked, then
// keeps that one while the pointer crosses others on its way to the card.
static void chosen_row(const LauncherTheme& theme){
    auto& io=ImGui::GetIO();
    static const char* rows[]={"First","Second","Third"};
    ImVec2 at[3]{};float side_w=300;int section_wanted=0;bool on=false;
    static PsxTabs page{"psx_chosen"};
    const auto draw=[&]{
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0,0));ImGui::SetNextWindowSize(ImVec2(probe_width,probe_height));
        ImGui::Begin("chosen-probe",nullptr,ImGuiWindowFlags_NoSavedSettings);
        PsxTabsPage look;look.title="";look.kicker="";look.side_explains=true;
        look.side_w=[&](int){return side_w;};look.side=[](int){ImGui::TextUnformatted("card");};
        if(ImGui::GetFrameCount()==page.last_frame+1)page.section=section_wanted;
        draw_psx_tabs(page,theme,{"One","Two"},look,[&](int){
            for(int i=0;i<3;++i){
                at[i]=ImGui::GetCursorScreenPos();at[i].x+=4;at[i].y+=6;
                ImGui::PushID(i);
                row_label_right(rows[i],theme,ImGui::GetFrameHeight());ImGui::Checkbox("##on",&on);
                ImGui::PopID();
            }
        });
        ImGui::End();ImGui::Render();
    };
    const auto settle=[&]{for(int i=0;i<40;++i)draw();};   // the tab slides in
    const auto point=[&](int i){io.AddMousePosEvent(at[i].x,at[i].y);draw();draw();};
    const auto click=[&](int i){point(i);io.AddMouseButtonEvent(0,true);draw();io.AddMouseButtonEvent(0,false);draw();draw();};
    const auto shows=[&](const char* label){return g_psx_card_now.label==label;};
    settle();
    point(0);assert(shows("First"));
    point(1);assert(shows("Second") && !g_psx_card_chosen);
    click(1);assert(shows("Second") && g_psx_card_chosen);
    point(2);point(0);assert(shows("Second"));
    io.AddMousePosEvent(probe_width-150,at[2].y);draw();draw();assert(shows("Second"));   // over the card
    click(2);assert(shows("Third"));
    point(0);assert(shows("Third"));
    // Another tab starts over, and so does a window with no room for the card.
    section_wanted=1;settle();assert(!g_psx_card_chosen);
    point(0);assert(shows("First"));
    click(1);assert(g_psx_card_chosen);
    side_w=0;draw();assert(!g_psx_card_chosen);
    click(2);assert(!g_psx_card_chosen);
    io.AddMousePosEvent(-1,-1);draw();
}
// ---- Every option by controller ----------------------------------------------
/* Walks the whole launcher with a virtual pad: from the open tab, each of the
 * four directions from every item it lands on. Whatever a mouse can press and
 * the pad never lands on fails, by name and page. The focus ring drawn around
 * each item must also lie inside the window, whole. */
struct PadItem { std::string label; ImRect box; bool off=false; };
static std::map<ImGuiID,PadItem> pad_items;
static int pad_cut=0;
void ImGuiTestEngineHook_ItemAdd(ImGuiContext* ctx,ImGuiID id,const ImRect& bb,const ImGuiLastItemData* data) {
    if(!id || !data || !std::strncmp(ctx->CurrentWindow->Name,"Debug##",7))return;
    for(auto* w:ctx->Windows)if(w->ChildId==id || w->MoveId==id || (!w->IDStack.empty() && ImGui::GetWindowScrollbarID(w,ImGuiAxis_Y)==id))return;   // a child window, not something to press
    PadItem& item=pad_items[id];item.box=bb;
    if(item.label.empty())item.label=std::string(ctx->CurrentWindow->Name)+" (no label) "+std::to_string(data->ItemFlags);
    item.off=(data->ItemFlags&ImGuiItemFlags_Disabled)!=0 || (ctx->CurrentWindow->Flags&ImGuiWindowFlags_NoInputs);
}
void ImGuiTestEngineHook_ItemInfo(ImGuiContext* ctx,ImGuiID id,const char* label,ImGuiItemStatusFlags) {
    const auto found=pad_items.find(id);
    if(found!=pad_items.end())found->second.label=std::string(ctx->CurrentWindow->Name)+" "+(label?label:"");
}
void ImGuiTestEngineHook_Log(ImGuiContext*,const char*,...){}
const char* ImGuiTestEngine_FindItemDebugLabel(ImGuiContext*,ImGuiID){return nullptr;}

static void pad_frame(LauncherModel& model,const LauncherTheme& theme) {
    ImGui::NewFrame();ui_motion::begin_frame();
    draw_ui(&model,theme,(int)probe_width,(int)probe_height);
    ImGui::Render();
}
static void pad_press(LauncherModel& model,const LauncherTheme& theme,ImGuiKey key) {
    auto& io=ImGui::GetIO();
    io.AddKeyEvent(key,true);pad_frame(model,theme);
    io.AddKeyEvent(key,false);pad_frame(model,theme);pad_frame(model,theme);
}
struct PadSpot { ImGuiWindow* window; ImRect rel; ImGuiID id,scope; ImGuiNavLayer layer; };
static PadSpot pad_spot() {
    const auto& g=*ImGui::GetCurrentContext();
    return {g.NavWindow,g.NavWindow ? g.NavWindow->NavRectRel[g.NavLayer] : ImRect(),g.NavId,g.NavFocusScopeId,g.NavLayer};
}
/* The ring lies inside the launcher, whole, and around something. */
static void pad_ring(const char* page) {
    ImVec2 a,b,mn,mx,cmn,cmx;
    if(!ImGui::RecompNavRect(&mn,&mx,&cmn,&cmx))return;
    const bool drawn=focus_ring_box(&a,&b);const float halo=px(4.0f);
    if(drawn && a.x>=halo && a.y>=halo && b.x<=probe_width-halo && b.y<=probe_height-halo && b.x-a.x>px(8) && b.y-a.y>px(8))return;
    std::fprintf(stderr,"  %s: focus ring off (%d) %.0f,%.0f to %.0f,%.0f, item %.0f,%.0f to %.0f,%.0f\n",page,drawn,a.x,a.y,b.x,b.y,mn.x,mn.y,mx.x,mx.y);
    ++pad_cut;
}
static int pad_walk(LauncherModel& model,const LauncherTheme& theme,const char* page) {
    auto& g=*ImGui::GetCurrentContext();
    for(int i=0;i<40;++i)pad_frame(model,theme);
    pad_items.clear();
    pad_press(model,theme,ImGuiKey_GamepadDpadDown);
    std::map<ImGuiID,PadSpot> seen;std::vector<ImGuiID> open;std::set<std::string> cut;
    const auto land=[&]{
        const PadSpot at=pad_spot();
        if(!at.id || seen.count(at.id))return;
        seen[at.id]=at;open.push_back(at.id);
    };
    land();
    while(!open.empty()) {
        const PadSpot from=seen[open.back()];open.pop_back();
        for(ImGuiKey key:{ImGuiKey_GamepadDpadUp,ImGuiKey_GamepadDpadDown,ImGuiKey_GamepadDpadLeft,ImGuiKey_GamepadDpadRight}) {
            ImGui::FocusWindow(from.window);
            ImGui::SetNavID(from.id,from.layer,from.scope,from.rel);
            ImGui::SetNavCursorVisible(true);
            ImGui::ScrollToRectEx(from.window,ImGui::WindowRectRelToAbs(from.window,from.rel));   // back in view, as it was
            pad_frame(model,theme);pad_frame(model,theme);
            pad_press(model,theme,key);
            land();pad_ring(page);
        }
    }
    int missed=0;
    for(const auto& entry:pad_items) {
        const PadItem& item=entry.second;
        if(item.off || seen.count(entry.first))continue;
        if((has(item.label,"##shell_find_shape") || has(item.label,"##shell_stop") || has(item.label,"##shell_disc_screen") || has(item.label,"##shell_disc_time")))continue;   // the mouse's own: Play and the chips do the same
        std::fprintf(stderr,"  %s: the pad never reaches \"%s\" at %.0f,%.0f\n",page,item.label.c_str(),item.box.Min.x,item.box.Min.y);
        ++missed;
    }
    return missed;
}
/* The page with everything on the disc, each kind as if it had been read: of
   the disc here there is only enough to open. */
static const char* const disc_image="psx_settings_draw_test.iso";
static void disc_begin() {
    std::vector<char> image(20*2048);std::memcpy(&image[16*2048],"\1CD001\1",7);
    std::ofstream(disc_image,std::ios::binary).write(image.data(),(std::streamsize)image.size());
    std::string index="@ Movies | All of them.\n# First\n";
    for(int i=0;i<9;++i)index+="movie | Movie "+std::to_string(i)+" | A.STR | 1\n";
    index+="@ Models\n# Some\n";for(int i=0;i<7;++i)index+="model | Model "+std::to_string(i)+" | A.BAF | 0x10 | 32\n";
    index+="# More\nmodel | Another | A.BAF | 0x10 | 32\n@ Places\n# Here\n";
    for(int i=0;i<5;++i)index+="view | View "+std::to_string(i)+" | A.BAF | 0x10 | 32 | 512x240\n";
    index+="tim | Icon | A.BAF | 0x10 | 32\n@ Music\n";for(int i=0;i<20;++i)index+="tune | Tune "+std::to_string(i)+" | A.BAF | 1 | 2 | 3\n";
    index+="@ Sounds\nkit | Kit | A.BAF | 2 | 3\n@ Voices\nvoice | Hello | A.XA | 1\n@ Pictures\ntim | Icon | A.BAF | 0x10 | 32\n@ Files\nfile | A.BAF | 2 MB | It.\n";
    shell_disc_release();shell_disc_fill(launcher_disc_index_parse(index));
    assert(g_shell_disc.index.tabs.size()==8 && !g_shell_disc.index.skipped && shell_disc_offered());
}
static void disc_stage(LauncherModel& model,const LauncherTheme& theme,int tab) {
    ShellDisc& s=g_shell_disc;
    s.tab=tab;shell_disc_clear_stage();
    for(int i=0;i<3;++i)pad_frame(model,theme);
    assert(s.item==s.first[tab] && !s.reader.failed());
    shell_disc_clear_stage();s.item=s.first[tab];s.look=0;s.ready=s.ok=s.heard=true;   // the reader's own answer comes too late
    const auto kind=s.items[s.item]->kind;
    ShellFindClip clip;clip.samples=std::make_shared<std::vector<int16_t>>((size_t)100,(int16_t)500);clip.shape.assign(kShellFindBars,0.5f);clip.seconds=1;clip.sides=1;clip.rate=100;
    if(kind==LauncherDiscItem::Movie){s.movie.frames=150;s.movie.fps=15;s.movie.w=320;s.movie.h=240;s.pictures.resize(1);}
    if(kind==LauncherDiscItem::View){s.pictures.resize(4);s.front.assign(3,0);}
    if(kind==LauncherDiscItem::Tim)s.pictures.resize(1);
    if(kind==LauncherDiscItem::Model)s.ok=false;   // models have their own test
    if(kind==LauncherDiscItem::Kit)s.clip.pads.assign(18,clip);
    if(kind==LauncherDiscItem::Tune || kind==LauncherDiscItem::Voice)s.clip=clip;
}
static void disc_end(){shell_disc_release();std::remove(disc_image);}
static void pad_reach(LauncherModel& model,const LauncherTheme& theme,RecompLauncherCGameInfo& game) {
    const char* ini="psx_settings_draw_test.ini";
    {std::ofstream out(ini);out<<"[shell]\nstyle = expedition\ndisplay_mods = a.title.mod2\n[finds]\ntitle = Hidden Finds\n"
        "model = One, A.BZZ#1, 0, 0, 0, About.\nscreen = Two, A.BZZ, 1@0:0, 8x8, About.\nsample = Three, A.BZZ, 0, About.\n"
        "note = Four, About.\nnote = Five, About.\n";}
    launcher_theme_load_game_overrides(ini);std::remove(ini);
    disc_begin();
    RecompLauncherCModProvider provider{};
    provider.feature_count=mods_features;provider.feature_get=mods_feature;provider.feature_option_get=mods_option;
    provider.feature_choice_get=general_choice;provider.feature_enable=mods_enable;provider.feature_set_option=set;
    provider.package_count=mods_packages;provider.package_get=mods_package;
    const auto* saved=model.mods;model.mods=&provider;game.mods=&provider;
    auto& io=ImGui::GetIO();
    io.BackendFlags|=ImGuiBackendFlags_HasGamepad;io.ConfigFlags|=ImGuiConfigFlags_NavEnableGamepad|ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::GetCurrentContext()->TestEngineHookItems=true;
    probe_width=1440;probe_height=900;io.DisplaySize=ImVec2(probe_width,probe_height);
    io.AddMousePosEvent(-FLT_MAX,-FLT_MAX);
    int missed=0;
    const auto open=[&](int tab){shell_open_tab(&model,tab);for(int i=0;i<3;++i)pad_frame(model,theme);};
    // Moves the focus to the item with this label and presses Accept.
    const auto accept=[&](ImGuiID id){
        ImGuiWindow* window=nullptr;auto& g=*ImGui::GetCurrentContext();
        for(auto* w:g.Windows)if(w->Active && pad_items[id].label.compare(0,std::strlen(w->Name)+1,std::string(w->Name)+" ")==0)window=w;
        assert(window);
        ImGui::FocusWindow(window);
        ImGui::SetNavID(id,ImGuiNavLayer_Main,g.NavFocusScopeId,ImGui::WindowRectAbsToRel(window,pad_items[id].box));
        ImGui::SetNavCursorVisible(true);pad_frame(model,theme);
        pad_press(model,theme,ImGuiKey_GamepadFaceDown);
    };
    const auto labelled=[&](const char* text){
        std::vector<ImGuiID> found;
        for(const auto& entry:pad_items)if(has(entry.second.label,text))found.push_back(entry.first);
        std::sort(found.begin(),found.end(),[&](ImGuiID a,ImGuiID b){return pad_items[a].box.Min.x<pad_items[b].box.Min.x;});
        return found;
    };
    // The disc still to choose, then ready to play; a window as small as it gets, then a wide one.
    for(const ImVec2 size:{ImVec2(1100,700),ImVec2(1440,900),ImVec2(1920,1080)}) {
        probe_width=size.x;probe_height=size.y;io.DisplaySize=size;
        for(int ready=0;ready<2;++ready) {
            model.setup_bios_ok=true;std::snprintf(model.rom_size,sizeof model.rom_size,"650 MB");
            model.rom_present=ready!=0;model.verify.verdict=ready;
            std::snprintf(model.rom_full,sizeof model.rom_full,"%s",ready ? "no-such-disc.cue" : "");
            open(SHELL_TAB_PLAY);missed+=pad_walk(model,theme,ready ? "Play" : "Play, no disc");
            if(ready){const auto play=labelled("##play");assert(play.size()==1 && !pad_items[play[0]].off);}
        }
        open(SHELL_TAB_CARDS);missed+=pad_walk(model,theme,"Memory Cards");
        open(SHELL_TAB_CONTROLS);missed+=pad_walk(model,theme,"Controls");
        for(int source=0;source<3;++source) {
            model.s.player_src[0]=source;launcher_model_set_view(&model,LNG_VIEW_CONTROLLER);
            for(int i=0;i<3;++i)pad_frame(model,theme);
            missed+=pad_walk(model,theme,"Configure");
        }
        for(int tab:{SHELL_TAB_SETTINGS,SHELL_TAB_MODS}) {   // each of their own tabs, opened with Accept
            const char* nav=tab==SHELL_TAB_SETTINGS ? "psx_settings_nav" : "psx_mods_nav";
            open(tab);pad_walk(model,theme,"");
            const auto tabs=labelled(nav);assert(tabs.size()==(tab==SHELL_TAB_SETTINGS ? 5u : 3u));
            for(size_t i=0;i<tabs.size();++i) {
                accept(tabs[i]);
                char name[64];std::snprintf(name,sizeof name,"%s, tab %d",shell_tab_label(tab),(int)i+1);
                missed+=pad_walk(model,theme,name);
            }
        }
        open(SHELL_TAB_FINDS);
        ShellFinds& f=g_shell_finds;f.loaded[0]=1;f.pictures=1;f.clips=1;   // as if a disc had been read
        f.clip[0].samples=std::make_shared<std::vector<int16_t>>((size_t)100,(int16_t)500);f.clip[0].shape.assign(kShellFindBars,0.5f);f.clip[0].tried=true;f.clip[0].seconds=1;
        for(int list:{(int)SHELL_FINDS_MODELS,(int)SHELL_FINDS_PICTURES,(int)SHELL_FINDS_SOUNDS,(int)SHELL_FINDS_NOTES}) {
            f.list=list;missed+=pad_walk(model,theme,"Hidden Finds");
        }
        std::snprintf(model.rom_full,sizeof model.rom_full,"%s",disc_image);
        for(int kind=0;kind<8;++kind) {
            open(SHELL_TAB_DISC);disc_stage(model,theme,kind);
            missed+=pad_walk(model,theme,(std::string("On the Disc, ")+g_shell_disc.index.tabs[kind].name).c_str());
        }
    }
    assert(!missed && !pad_cut);
    disc_end();
    // A title's own switch on Display, as 60 FPS is, turns on and off with Accept.
    open(SHELL_TAB_SETTINGS);pad_walk(model,theme,"");accept(labelled("psx_settings_nav")[0]);pad_walk(model,theme,"Settings");
    const bool was=mods_on[2];int own=0;
    for(ImGuiID id:labelled("##switch")) {
        accept(id);const bool turned=(bool)mods_on[2]!=was;
        accept(id);assert((bool)mods_on[2]==was);
        own+=turned;
    }
    assert(own==1);
    // Back closes an open list and stays on it, instead of jumping to PLAY.
    launcher_model_set_view(&model,LNG_VIEW_CONTROLLER);pad_walk(model,theme,"Configure");
    auto lists=labelled("/cfg_src_");   // "Player 1 plays with" is the first list on the page
    lists.erase(std::remove_if(lists.begin(),lists.end(),[&](ImGuiID id){return !has(pad_items[id].label,"(no label)");}),lists.end());
    assert(!lists.empty());
    const auto popup=[]{return ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);};
    accept(lists[0]);assert(popup());
    pad_press(model,theme,ImGuiKey_GamepadFaceRight);
    assert(!popup() && ImGui::GetCurrentContext()->NavId==lists[0]);
    model.mods=saved;game.mods=saved;
}
// ---- The same few moves everywhere -------------------------------------------
/* From every item on every page: Start reaches PLAY, Up into a row of tabs lands
 * on the open one, and Down from the title strip lands on the page's main item. */
static std::string pad_name(ImGuiID id) {
    const auto at=pad_items.find(id);
    if(at==pad_items.end()){const auto& g=*ImGui::GetCurrentContext();return "nothing "+std::to_string(id)+(g.NavWindow ? std::string(" in ")+g.NavWindow->Name : "");}
    char where[48];std::snprintf(where,sizeof where," %.0f,%.0f",at->second.box.Min.x,at->second.box.Min.y);
    std::string label=at->second.label;const size_t cut=label.rfind('/');
    return (cut==std::string::npos ? label : label.substr(cut+1))+where;
}
static int pad_even(LauncherModel& model,const LauncherTheme& theme,const char* page) {
    auto& g=*ImGui::GetCurrentContext();
    const auto strip=[&](ImGuiID id){return has(pad_items[id].label,"##shell_tab") || has(pad_items[id].label,"##shell_win");};
    const bool print=std::getenv("RUI_PAD_MAP")!=nullptr;
    for(int i=0;i<40;++i)pad_frame(model,theme);
    pad_items.clear();
    ImGui::SetNavCursorVisible(true);
    pad_press(model,theme,ImGuiKey_GamepadStart);
    const ImGuiID play=g.NavId;int wrong=0;
    const auto bad=[&](const char* what,ImGuiID from){++wrong;std::fprintf(stderr,"  %s: %s from %s gave %s\n",page,what,pad_name(from).c_str(),pad_name(g.NavId).c_str());};
    if(!has(pad_items[play].label,"##play"))bad("Start",0);
    std::map<ImGuiID,PadSpot> seen;std::map<ImGuiID,int> far;std::vector<ImGuiID> open{play};seen[play]=pad_spot();far[play]=0;
    ImGuiID home=0,tab=0;
    for(size_t n=0;n<open.size();++n) {
        const PadSpot from=seen[open[n]];
        if(print)std::fprintf(stderr,"%s [%d] %s:",page,far[from.id],pad_name(from.id).c_str());
        for(ImGuiKey key:{ImGuiKey_GamepadDpadUp,ImGuiKey_GamepadDpadDown,ImGuiKey_GamepadDpadLeft,ImGuiKey_GamepadDpadRight,ImGuiKey_GamepadStart}) {
            ImGui::FocusWindow(from.window);ImGui::SetNavID(from.id,from.layer,from.scope,from.rel);ImGui::SetNavCursorVisible(true);
            ImGui::ScrollToRectEx(from.window,ImGui::WindowRectRelToAbs(from.window,from.rel));
            pad_frame(model,theme);pad_frame(model,theme);
            pad_press(model,theme,key);
            const ImGuiID to=g.NavId;
            if(print && key!=ImGuiKey_GamepadStart)std::fprintf(stderr," %s",to==from.id ? "-" : pad_name(to).c_str()),std::fprintf(stderr," |");
            if(to && !seen.count(to)){seen[to]=pad_spot();far[to]=far[from.id]+1;open.push_back(to);}
            if(key==ImGuiKey_GamepadStart && to!=play)bad("Start",from.id);
            if(key==ImGuiKey_GamepadDpadDown && strip(from.id)){if(!home)home=to;if(to!=home || strip(to))bad("Down",from.id);}
            if(key==ImGuiKey_GamepadDpadUp && strip(to) && !strip(from.id)){if(!tab)tab=to;if(to!=tab || !has(pad_items[to].label,"##shell_tab"))bad("Up",from.id);}
        }
        if(print)std::fputc('\n',stderr);
    }
    if(!home || !tab)bad("No way to or from the title strip,",0);
    return wrong;
}
static void pad_moves(LauncherModel& model,const LauncherTheme& theme,RecompLauncherCGameInfo& game) {
    const char* ini="psx_settings_draw_test.ini";
    {std::ofstream out(ini);out<<"[shell]\nstyle = expedition\n[map]\nimage = none.jpg\nsave = X\noffset = 0x200\nunit = chapters\n"
        "stop = One, 0.16, 0.32, 0.6=A, 1.6=B\nstop = Two, 0.86, 0.77, 0.5=A, 1.5=B\nstop = Three, 0.57, 0.57, 0.4=A, 1.4=B\n"
        "stop = Four, 0.42, 0.21, 0.3=A, 1.3=B\nstop = Five, 0.55, 0.44, 0.2=A, 1.2=B\nstop = Six, 0.28, 0.54, 0.1=A, 1.1=B\nstop = Seven, 0.25, 0.49, 0.0=A, 1.0=B\n"
        "[news]\nline = New: something.\nline = Newer: something else.\nmore = https://example.com\n"
        "[finds]\ntitle = Hidden Finds\nmodel = One, A.BAF, 0x10, 0x10, 0, About.\nnote = Four, About.\nnote = Five, About.\nnote = Six, About.\n";}
    launcher_theme_load_game_overrides(ini);std::remove(ini);
    disc_begin();
    RecompLauncherCModProvider provider{};
    provider.feature_count=mods_features;provider.feature_get=mods_feature;provider.feature_option_get=mods_option;
    provider.feature_choice_get=general_choice;provider.feature_enable=mods_enable;provider.feature_set_option=set;
    provider.package_count=mods_packages;provider.package_get=mods_package;
    const auto* saved=model.mods;model.mods=&provider;game.mods=&provider;
    auto& g=*ImGui::GetCurrentContext();
    model.rom_present=true;model.verify.verdict=1;std::snprintf(model.rom_full,sizeof model.rom_full,"no-such-disc.cue");
    g_shell_finds.list=SHELL_FINDS_NOTES;
    int wrong=0;
    for(const ImVec2 size:{ImVec2(1100,700),ImVec2(1440,900),ImVec2(1920,1080)}) {
        probe_width=size.x;probe_height=size.y;ImGui::GetIO().DisplaySize=size;
        shell_load_art();g_shell_art.map.id=1;g_shell_art.map.w=1000;g_shell_art.map.h=600;
        shell_open_tab(&model,SHELL_TAB_PLAY);
        for(int tab:{SHELL_TAB_PLAY,SHELL_TAB_CONTROLS,SHELL_TAB_CARDS,SHELL_TAB_MODS,SHELL_TAB_SETTINGS,SHELL_TAB_DISC,SHELL_TAB_FINDS}) {
            if(tab==SHELL_TAB_DISC)std::snprintf(model.rom_full,sizeof model.rom_full,"%s",disc_image);
            shell_open_tab(&model,tab);wrong+=pad_even(model,theme,shell_tab_label(tab));
            if(const char* folder=std::getenv("RUI_PAD_SHOTS")) {
                pad_press(model,theme,ImGuiKey_GamepadDpadUp);for(int i=0;i<30;++i)pad_frame(model,theme);
                capture(std::filesystem::path(folder)/(std::string(shell_tab_label(tab))+"-"+std::to_string((int)size.x)+".png"),1);
            }
        }
        // R1 walks every tab in order and lands on the main item; L1 walks back.
        shell_open_tab(&model,SHELL_TAB_PLAY);for(int i=0;i<3;++i)pad_frame(model,theme);
        for(ImGuiKey key:{ImGuiKey_GamepadR1,ImGuiKey_GamepadL1})for(int tab=0;tab<SHELL_TAB__COUNT+2;++tab) {
            pad_press(model,theme,key);for(int i=0;i<3;++i)pad_frame(model,theme);
            if(!g.NavId || has(pad_items[g.NavId].label,"##shell_tab")){++wrong;std::fprintf(stderr,"  %s opened with the focus on %s\n",shell_tab_label(shell_active_tab(&model)),pad_name(g.NavId).c_str());}
        }
        assert(shell_active_tab(&model)==SHELL_TAB_PLAY && has(pad_items[g.NavId].label,"##play"));
        // On Controls R2 changes the player, and R1 still changes the page.
        shell_open_tab(&model,SHELL_TAB_CONTROLS);for(int i=0;i<4;++i)pad_frame(model,theme);
        const int player=launcher_model_player_tab(&model);
        pad_press(model,theme,ImGuiKey_GamepadR2);assert(launcher_model_player_tab(&model)!=player);
        pad_press(model,theme,ImGuiKey_GamepadL2);assert(launcher_model_player_tab(&model)==player);
        pad_press(model,theme,ImGuiKey_GamepadR1);assert(launcher_model_player_tab(&model)==player && shell_active_tab(&model)==SHELL_TAB_CARDS);
        // R2 does the same for Settings' own tabs; B leaves Configure for Controls.
        shell_open_tab(&model,SHELL_TAB_SETTINGS);for(int i=0;i<4;++i)pad_frame(model,theme);
        const ImGuiID first=g.NavId;pad_press(model,theme,ImGuiKey_GamepadR2);pad_frame(model,theme);
        assert(g.NavId!=first && has(pad_items[g.NavId].label,"psx_settings_nav"));
        pad_press(model,theme,ImGuiKey_GamepadL2);pad_frame(model,theme);assert(g.NavId==first);
        // And for the kinds of things on the disc.
        shell_open_tab(&model,SHELL_TAB_DISC);for(int i=0;i<4;++i)pad_frame(model,theme);
        assert(g_shell_disc.tab==0);pad_press(model,theme,ImGuiKey_GamepadR2);pad_frame(model,theme);
        assert(g_shell_disc.tab==1);pad_press(model,theme,ImGuiKey_GamepadL2);pad_frame(model,theme);assert(g_shell_disc.tab==0);
        disc_stage(model,theme,0);pad_frame(model,theme);pad_press(model,theme,ImGuiKey_GamepadDpadDown);
        const ImGuiID chosen=g.NavId;assert(chosen && chosen==g_nav_list.id);   // from its edge to the stage, and back
        pad_press(model,theme,ImGuiKey_GamepadDpadRight);pad_press(model,theme,ImGuiKey_GamepadDpadRight);
        assert(g.NavId==g_nav_stage.id);pad_press(model,theme,ImGuiKey_GamepadDpadLeft);assert(g.NavId==chosen);
        launcher_model_set_view(&model,LNG_VIEW_CONTROLLER);for(int i=0;i<4;++i)pad_frame(model,theme);
        pad_press(model,theme,ImGuiKey_GamepadFaceRight);assert(shell_active_tab(&model)==SHELL_TAB_CONTROLS && model.view==LNG_VIEW_DASHBOARD);
    }
    // With nothing shown yet, the first press shows where the focus is and stays there.
    shell_open_tab(&model,SHELL_TAB_PLAY);pad_press(model,theme,ImGuiKey_GamepadStart);
    const ImGuiID play=g.NavId;ImGui::SetNavCursorVisible(false);pad_frame(model,theme);pad_frame(model,theme);
    pad_press(model,theme,ImGuiKey_GamepadDpadDown);assert(g.NavId==play && g.NavCursorVisible);
    pad_press(model,theme,ImGuiKey_GamepadDpadDown);assert(g.NavId!=play);
    assert(!wrong);
    disc_end();
    g_shell_art.map.id=0;model.mods=saved;game.mods=saved;
}
int main() {
    RecompLauncherCModProvider provider{};
    provider.feature_count=features;provider.feature_get=feature;provider.feature_option_get=option;
    provider.feature_enable=enable;provider.feature_set_option=set;
    RecompLauncherCGameInfo game{};launcher_profile_apply("psx",&game);
    game.name="settings fixture";game.mods=&provider;game.has_bios=1;
    game.has_frame_interp=1;game.aspect_mask=7;game.has_render_pipeline=1;
    game.frame_generation_hidden=0; // The paired runtime offers this supported control.
    RecompLauncherCSettings settings{};settings.renderer=1;settings.frame_interp=1;settings.frame_interp_fps=120;
    settings.render_thread=1;settings.present_thread=1;settings.frame_generation=1;settings.vsync=RECOMP_LAUNCHER_VSYNC_VRR;
    LauncherModel model{};launcher_model_init(&model,&settings,&game,nullptr);
    const auto before=model.s;
    IMGUI_CHECKVERSION();ImGui::CreateContext();auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;io.DisplaySize=ImVec2(1280,720);io.DeltaTime=1.0f/60.0f;
    const auto theme=launcher_theme_psx();g_th=&theme;apply_theme_style(theme);
    ImFontConfig font; font.SizePixels=theme.font_body;
    if (const char* path=std::getenv("RUI_LAYOUT_FONT")) io.Fonts->AddFontFromFileTTF(path,theme.font_body,&font);
    else io.Fonts->AddFontDefault(&font);
    unsigned char* pixels;int width,height;io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    frame(model,theme);frame(model,theme);
    // Settings opens on Display; each section holds its own rows and no others.
    std::string text=page_text(model,theme);
    for(const char* label:{"Fullscreen","VSync","Aspect ratio"})assert(has(text,label));
    for(const char* label:{"Renderer","Render thread","Internal resolution","Picture preset","BIOS file"})assert(!has(text,label));
    click_section(model,theme,PSX_SEC_GRAPHICS);text=page_text(model,theme);
    for(const char* label:{"Picture preset","Internal resolution","Antialiasing","PGXP (steadier 3D)",
                           "Texture filtering","Dithering","CRT filter","Scanlines","Renderer"})assert(has(text,label));
    for(const char* label:{"Fullscreen","VSync","Aspect ratio","Render thread","Automatic resolution"})assert(!has(text,label));
    assert(text.find("Internal resolution")<text.find("Texture filtering") &&
           text.find("Texture filtering")<text.find("Renderer"));
    click_section(model,theme,PSX_SEC_AUDIO);text=page_text(model,theme);
    assert(has(text,"Volume") && has(text,"Audio buffer"));
    // No shell in this fixture, so Controls is a section and the card folder is under System.
    click_section(model,theme,PSX_SEC_CONTROLS);text=page_text(model,theme);
    assert(has(text,"Select button shortcuts") && has(text,"Lower input delay"));
    click_section(model,theme,PSX_SEC_SYSTEM);text=page_text(model,theme);
    for(const char* label:{"Rewind buffer","Skip PlayStation intro","Default card folder"})assert(has(text,label));
    click_section(model,theme,PSX_SEC_ADVANCED);text=page_text(model,theme);
    for(const char* label:{"BIOS file","Fast BIOS calls","Automatic resolution","Tolerance","Render thread",
                           "Present thread","Projection scale"})assert(has(text,label));
    // Everything the host offers has a place in the table.
    assert(!has(text,"Other"));
    assert(visited_general.size()+visited_display.size()+visited_pgxp.size()==provider_controls());
    assert(visited_packages.size()==6);
    assert(visited_general.count("video.fast_boot") && visited_general.count("audio.buffer_ms"));
    assert(visited_display.count("video.pgxp_tolerance") && visited_display.count("video.fov_scale"));
    assert(visited_display.count("video.dynamic_resolution") && visited_display.count("video.supersample_disable_at_lines"));
    assert(visited_pgxp.count("video.geometry_correction") && visited_pgxp.count("video.perspective_texturing"));
    // A preset finds a setting on whichever page the host lists it.
    {RecompLauncherCModFeature f{};RecompLauncherCModOption o{};
     assert(psx_find_option(&model,"psx.runtime.settings",nullptr,"video.geometry_correction",f,o) && !strcmp(f.id,"pgxp"));
     assert(psx_preset_entry(&model,kPsxPreset[3],f,o));}
    // The real Display drawer also emits all six previously gated controls.
    ImGui::NewFrame();ImGui::Begin("display-rows");ImGui::LogToBuffer();draw_display_controls(&model,theme);
    const std::string log=ImGui::GetCurrentContext()->LogBuffer.c_str();ImGui::LogFinish();ImGui::End();ImGui::Render();
    for(const char* label:{"Render thread","Present thread","Smooth motion","Frame interpolation","Presentation target","Aspect ratio"}) {
        if (log.find(label)==std::string::npos)
            std::fprintf(stderr,"Missing display label: %s\nActual log:\n%s\n",label,log.c_str());
        assert(log.find(label)!=std::string::npos);
    }
    for(const char* package:packages)assert(launcher_settings_group(package));
    assert(!launcher_settings_group("third.party.game-plugin"));
    assert(!memcmp(&before,&model.s,sizeof before));
    frame(model,theme,false);frame(model,theme); // ImGui queues programmatic tab selection for the next frame.
    // Leaving Settings and coming back starts at Display again.
    assert(has(page_text(model,theme),"Fullscreen"));
    // A host that lists its own resolutions gets the native row, not the package.
    {
        static const char* labels[]={"Native","720p","1080p","Match display"};
        static const int values[]={1,720,1080,-1};
        const bool had_supersampling=model.has_supersampling;
        model.internal_resolution_labels=labels;model.internal_resolution_values=values;
        model.num_internal_resolutions=4;model.has_supersampling=true;
        visited_packages.clear();
        g_psx_compact_settings=true;
        ImGui::NewFrame();ImGui::Begin("native-resolution");ImGui::LogToBuffer();draw_display_controls(&model,theme);
        const std::string rows=ImGui::GetCurrentContext()->LogBuffer.c_str();ImGui::LogFinish();ImGui::End();ImGui::Render();
        g_psx_compact_settings=false;
        assert(rows.find("Internal resolution")!=std::string::npos);
        assert(!visited_packages.count("psx.enhancement.internal-resolution"));
        assert(psx_native_resolution_preset(&model));
        assert(psx_native_resolution_index(&model,false)==0 && psx_native_resolution_index(&model,true)==2);
        model.internal_resolution_labels=nullptr;model.internal_resolution_values=nullptr;
        model.num_internal_resolutions=0;model.has_supersampling=had_supersampling;
    }
    search(model,theme);
    general_mods(model,theme,game);
    hidden_settings(model,theme);
    preset_mods(model,game);
    mods_page(model,theme,game);
    chosen_row(theme);
    pad_reach(model,theme,game);
    pad_moves(model,theme,game);
    if (const char* folder=std::getenv("RUI_LAYOUT_CAPTURE_DIR")) render_sections(model,theme,folder);
    ImGui::DestroyContext();
    puts("PASS: production Settings drawer Display default/reentry,rows in their own sections,search,hidden settings,every provider control+6 real widgets,preserved values,built-in grouping,plugin boundary,every option by controller;CPU-only");
    return 0;
}
