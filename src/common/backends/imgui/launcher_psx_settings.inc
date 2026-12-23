// PSX Settings composition. The host provider remains the owner of all values.
//
// The host's player settings arrive as the package psx.runtime.settings, one
// option per setting. Which tab, group and name each one gets is decided here
// (kPsxRows), so a setting has one home and one name whatever page the host
// lists it on. A controller-device option (device_option) is drawn on the
// Controller page instead.
static const char kPsxSettingsPackage[]="psx.runtime.settings";

static bool psx_feature(LauncherModel* m, const char* package, const char* id,
                        RecompLauncherCModFeature& out) {
    const auto* p = m->mods;
    if (!p || !p->feature_count || !p->feature_get) return false;
    for (int i=0,n=p->feature_count(p->ctx); i<n; ++i)
        if (p->feature_get(p->ctx,i,&out) && !strcmp(out.package_id,package) && !strcmp(out.id,id)) return true;
    return false;
}
/* Finds one option. A null feature searches every feature of the package, so a
 * setting the host moves to another page keeps its preset entry. */
static bool psx_find_option(LauncherModel* m, const char* package, const char* feature,
                            const char* option, RecompLauncherCModFeature& f,
                            RecompLauncherCModOption& o) {
    const auto* p = m->mods;
    if (!p || !p->feature_count || !p->feature_get || !p->feature_option_get) return false;
    for (int i=0,n=p->feature_count(p->ctx); i<n; ++i) {
        if (!p->feature_get(p->ctx,i,&f) || strcmp(f.package_id,package) || (feature && strcmp(f.id,feature)))
            continue;
        for (int j=0; j<f.option_count; ++j)
            if (p->feature_option_get(p->ctx,f.package_id,f.id,j,&o) && !strcmp(o.id,option)) return true;
    }
    return false;
}
static bool psx_choice_has(LauncherModel* m, const RecompLauncherCModFeature& f,
                           const RecompLauncherCModOption& o, const char* value) {
    if (o.type!=RECOMP_MOD_OPTION_CHOICE) return true;
    const auto* p = m->mods;
    if (!p->feature_choice_get) return false;
    for (int c=0; c<o.choice_count; ++c) {
        RecompLauncherCModChoice choice{};
        if (p->feature_choice_get(p->ctx,f.package_id,f.id,o.id,c,&choice) && !strcmp(choice.value,value)) return true;
    }
    return false;
}

// ---- Picture presets -------------------------------------------------------
struct PsxPresetValue { const char *package, *feature, *option, *faithful, *best; };
static const PsxPresetValue kPsxPreset[] = {
    {kPsxSettingsPackage, nullptr, "video.antialiasing", "false", "true"},
    {kPsxSettingsPackage, nullptr, "video.texture_filtering", "nearest", "bilinear"},
    {kPsxSettingsPackage, nullptr, "video.fmv_filter", "nearest", "bicubic"},
    {kPsxSettingsPackage, nullptr, "video.geometry_correction", "false", "true"},
    {kPsxSettingsPackage, nullptr, "video.perspective_texturing", "false", "true"},
    {kPsxSettingsPackage, nullptr, "video.antialiasing_mode", "off", "fxaa_hq"},
    {kPsxSettingsPackage, nullptr, "video.dithering", "on", "fine"},
    {kPsxSettingsPackage, nullptr, "video.texture_lod", "off", "mipmap"},
    {kPsxSettingsPackage, nullptr, "video.anisotropic_filtering", "1", "16"},
    {kPsxSettingsPackage, nullptr, "video.fmv_chroma_smoothing", "false", "true"},
    {kPsxSettingsPackage, nullptr, "video.accurate_blending", "true", "true"},
    {kPsxSettingsPackage, nullptr, "video.bloom", "0", "0"},
    {kPsxSettingsPackage, nullptr, "video.post_shader", "", ""},
    {kPsxSettingsPackage, nullptr, "video.crt_filter", "raw", "raw"},
    {kPsxSettingsPackage, nullptr, "video.scanlines", "false", "false"},
    {kPsxSettingsPackage, nullptr, "video.supersample", "1", "1"},
};
// The internal resolution when the host has no native resolution list.
static const PsxPresetValue kPsxPresetRuntimeResolution =
    {kPsxSettingsPackage, nullptr, "video.internal_resolution", "1x", "4x"};
/* A title's [shell] best_resolution replaces Best's 4x: a comma-separated list
 * whose first choice Best sets. Returns the choice at `index`, empty past the end. */
static std::string psx_title_best_resolution(int index) {
    std::string list=launcher_theme_game_shell()->best_resolution;
    for (size_t at=0; at<=list.size() && !list.empty();) {
        const size_t comma=std::min(list.find(',',at),list.size());
        size_t b=at,e=comma;
        while (b<e && list[b]==' ') ++b;
        while (e>b && list[e-1]==' ') --e;
        if (index--==0) return list.substr(b,e-b);
        at=comma+1;
    }
    return {};
}
/* Whether a value is Best's for this entry. The title's other listed
 * resolutions count too, so picking one by hand does not turn Best off. */
static bool psx_preset_is_best(const PsxPresetValue& item, const char* value) {
    if (!strcmp(value,item.best)) return true;
    if (strcmp(item.option,kPsxPresetRuntimeResolution.option)) return false;
    std::string choice;
    for (int i=1; !(choice=psx_title_best_resolution(i)).empty(); ++i)
        if (choice==value) return true;
    return false;
}
// Presets change visual PGXP overrides only. The player's CPU propagation,
// precise culling and title-specific tuning remain untouched.

/* The native resolution list's entry for a preset: native (1) for Faithful,
 * 1080 lines for Best (the list's nearest entry to the resolution package's 4x,
 * 960 lines). -1 when the host's list has no such entry. */
static int psx_native_resolution_index(LauncherModel* m, bool best) {
    const int want = best ? 1080 : 1;
    for (int i=0,n=launcher_model_internal_resolution_count(m); i<n; ++i)
        if (m->internal_resolution_values[i]==want) return i;
    return -1;
}
static bool psx_native_resolution_preset(LauncherModel* m) {
    return launcher_model_internal_resolution_offered(m) &&
           psx_native_resolution_index(m,false)>=0 && psx_native_resolution_index(m,true)>=0;
}
/* An entry the data allows: the option exists, is not overridden, and offers
 * both preset values. Entries the host does not offer are left out, so a
 * preset applies to what this host has instead of being disabled outright. */
static bool psx_preset_entry(LauncherModel* m, const PsxPresetValue& item,
                             RecompLauncherCModFeature& f, RecompLauncherCModOption& o) {
    return psx_find_option(m,item.package,item.feature,item.option,f,o) && !o.disabled &&
           psx_choice_has(m,f,o,item.faithful) && psx_choice_has(m,f,o,item.best);
}
template <typename Fn> static int psx_preset_each(LauncherModel* m, Fn&& fn) {
    int count=0;
    RecompLauncherCModFeature f{}; RecompLauncherCModOption o{};
    for (const auto& item:kPsxPreset)
        if (psx_preset_entry(m,item,f,o)) { ++count; if (!fn(item,f,o)) return -1; }
    const std::string title_best=psx_title_best_resolution(0);
    PsxPresetValue resolution=kPsxPresetRuntimeResolution;
    if (!title_best.empty()) resolution.best=title_best.c_str();
    if (!launcher_model_internal_resolution_offered(m) && psx_preset_entry(m,resolution,f,o)) {
        ++count; if (!fn(resolution,f,o)) return -1;
    }
    return count;
}
/* The title's own mods that belong to a preset ([shell] best_mods): Best turns
 * them on and Faithful turns them off. Calls fn for each; returns how many. */
template <typename Fn> static int psx_preset_mods(LauncherModel* m, Fn&& fn) {
    const auto* p=m->mods;
    if (!p || !p->feature_count || !p->feature_get || !p->feature_enable) return 0;
    int count=0;
    for (int i=0,n=p->feature_count(p->ctx); i<n; ++i) {
        RecompLauncherCModFeature f{};
        if (!p->feature_get(p->ctx,i,&f) || !launcher_theme_game_best_mod(f.package_id) ||
            !launcher_mod_feature_listed(p,&f)) continue;
        ++count; fn(f);
    }
    return count;
}
// Those mods by name, for the presets' own words: "60 FPS". Empty when none.
static std::string psx_preset_mod_names(LauncherModel* m) {
    std::string names;
    psx_preset_mods(m,[&](const RecompLauncherCModFeature& f) { names+=(names.empty() ? "" : ", ")+std::string(ui_text(f.name)); });
    return names;
}
static bool psx_preset_ready(LauncherModel* m) {
    const auto* p=m->mods;
    return p && p->feature_option_get && p->feature_set_option &&
           launcher_model_can_open_mods(m) && m->has_renderer;
}
static bool psx_preset_available(LauncherModel* m) {
    if (!psx_preset_ready(m)) return false;
    return psx_native_resolution_preset(m) ||
           psx_preset_each(m,[](const PsxPresetValue&,const RecompLauncherCModFeature&,
                                const RecompLauncherCModOption&) { return true; })>0;
}
/* 0 Faithful, 1 Best, -1 neither. `best_but_mods` reports a picture that is
 * Best in every setting with one of the preset's mods still off: what a player
 * who chose Best before the title added the mod has. */
static int psx_current_preset(LauncherModel* m, bool* best_but_mods=nullptr) {
    if (best_but_mods) *best_but_mods=false;
    if (!psx_preset_available(m)) return -1;
    bool faithful=true,best=true;
    psx_preset_each(m,[&](const PsxPresetValue& item,const RecompLauncherCModFeature&,
                          const RecompLauncherCModOption& o) {
        faithful &= !strcmp(o.value,item.faithful);
        best &= psx_preset_is_best(item,o.value);
        return true;
    });
    if (psx_native_resolution_preset(m)) {
        const int i=launcher_model_internal_resolution_index(m);
        faithful &= i==psx_native_resolution_index(m,false);
        best &= i==psx_native_resolution_index(m,true);
    }
    // Both are 4:3, with original motion and no adaptive widescreen or shader.
    if (m->s.renderer!=1 || m->s.aspect_index || m->s.widescreen ||
        m->s.frame_interp || m->s.frame_generation) return -1;
    bool mods_on=true,mods_off=true;
    psx_preset_mods(m,[&](const RecompLauncherCModFeature& f) { (f.enabled ? mods_off : mods_on)=false; });
    if (best_but_mods) *best_but_mods=best && !mods_on;
    return faithful && mods_off ? 0 : best && mods_on ? 1 : -1;
}
static bool psx_apply_preset(LauncherModel* m, bool best) {
    if (!psx_preset_available(m)) return false;
    const auto* p=m->mods;
    const int written=psx_preset_each(m,[&](const PsxPresetValue& item,const RecompLauncherCModFeature& f,
                                             const RecompLauncherCModOption& o) {
        return p->feature_set_option(p->ctx,f.package_id,f.id,o.id,best?item.best:item.faithful)!=0;
    });
    if (written<0) { mod_note_error(m); return false; } // Never label a partial/rejected write as a preset.
    if (psx_native_resolution_preset(m))
        launcher_model_set_internal_resolution(m,psx_native_resolution_index(m,best));
    launcher_model_set_renderer(m,1); // PSX ABI: software=0, OpenGL=1.
    m->s.aspect_index=0; m->s.widescreen=0;
    m->s.frame_interp=0; m->s.frame_generation=0;
    bool mods_ok=true;
    psx_preset_mods(m,[&](const RecompLauncherCModFeature& f) {
        if ((f.enabled!=0)!=best && !launcher_mod_enable_feature(m,&f,best ? 1 : 0)) mods_ok=false;
    });
    if (!mods_ok) { mod_note_error(m); return false; }
    if (m->has_bios && m->bios_verify_for_rom_cb) launcher_model_refresh_bios_status(m);
    return true;
}
static void draw_psx_presets(LauncherModel* m) {
    const int selected=psx_current_preset(m);
    ImGui::TextUnformatted(ui_text("Picture preset")); ImGui::SameLine();
    ImGui::TextDisabled("%s",ui_text(selected<0?"Custom":selected?"Best":"Faithful"));
    ImGui::BeginDisabled(!psx_preset_available(m));
    if (ImGui::Button(ui_text("Faithful"))) psx_apply_preset(m,false);
    ImGui::SameLine();
    if (ImGui::Button(ui_text("Best"))) psx_apply_preset(m,true);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip(); ImGui::PushTextWrapPos(px(360));
        ImGui::TextUnformatted("Faithful: native resolution, 4:3, original geometry, nearest filtering and PS1 dithering.\n"
            "Best: high resolution, corrected geometry/textures and higher-quality filtering. More GPU work; hardware may limit resolution.\n"
            "Both use 4:3 and keep original game timing and motion. A preset sets only the settings this game offers. "
            "Audio, bindings, cards and game-specific tuning are retained. "
            "Applies next launch; explicit command-line and environment overrides still win.");
        const std::string mods=psx_preset_mod_names(m);
        if (!mods.empty()) ImGui::Text("Best also turns on %s; Faithful turns it off.",mods.c_str());
        ImGui::PopTextWrapPos(); ImGui::EndTooltip();
    }
    ImGui::Spacing();
}

// ---- The rows' surroundings ---------------------------------------------------
static void psx_open_controls_page(LauncherModel* m);
static void psx_rows_begin(const char* title) {
    g_psx_compact_settings=true;
    g_psx_rows_ruled=true;
    g_psx_row_rule_next=false;
    g_psx_section_has_content=false;
    g_psx_section_title=title;
    g_psx_group.clear();
}
static void psx_rows_end() {
    psx_row_close(ImGui::GetCursorPosY()-ImGui::GetStyle().ItemSpacing.y);
    g_psx_section_title=nullptr;
    g_psx_rows_ruled=false;
    g_psx_compact_settings=false;
    g_psx_row_tip.clear();
}
// ---- The map: where every setting lives --------------------------------------
/* One home per setting, in the order the page shows them. The host's page and
 * heading for an option are not used: this table says which section and group
 * it is in, what it is called, what pointing at its name says, the choices in
 * words, and what has to be on for it to do anything. An option the table does
 * not know still shows, under Advanced > Other, with the host's own label.
 * docs/SETTINGS_STANDARD.md has the same map; a title's in-game menu uses the
 * same names (RecompRuntimeUiPlace.label). */
enum PsxSection { PSX_SEC_DISPLAY, PSX_SEC_GRAPHICS, PSX_SEC_AUDIO, PSX_SEC_CONTROLS,
                  PSX_SEC_SYSTEM, PSX_SEC_ADVANCED, PSX_SEC_COUNT,
                  PSX_SEC_CARDS };   // on the Memory Cards page, or System without one
static const char* const kPsxSectionNames[PSX_SEC_COUNT]={
    "Display","Graphics","Audio","Controls","System","Advanced"};
struct PsxRowSpec {
    const char* id;
    int section;
    const char *group,*label,*tip;
    const char* choices;   // "value=What it says|...": a dropdown of those the host accepts
    const char* needs;     // another boolean setting that has to be on
};
static const char kPsxPgxp[]="video.geometry_correction",kPsxPgxpTextures[]="video.perspective_texturing";
static const PsxRowSpec kPsxRows[]={
    {"video.internal_resolution",PSX_SEC_GRAPHICS,"Picture","Internal resolution",
     "How finely the game's 3D is drawn. 1x is the PlayStation's own; higher is sharper and works the GPU harder."},
    {"video.antialiasing_mode",PSX_SEC_GRAPHICS,"Picture","Antialiasing",
     "Smooths jagged edges in the finished picture.","off=Off|fxaa=FXAA|fxaa_hq=FXAA (high quality)"},
    // Two settings behind one row: psx_pgxp_row.
    {kPsxPgxp,PSX_SEC_GRAPHICS,"Picture","PGXP (steadier 3D)",
     "Stops polygons wobbling and textures warping. Models fixes the first, textures the second, On does both."},
    {"video.texture_filtering",PSX_SEC_GRAPHICS,"Picture","Texture filtering",
     "Nearest is the console's look, Bilinear softens, xBR rounds pixel-art edges. Stable 3D filters only the 3D, on OpenGL."},
    {"video.antialiasing",PSX_SEC_GRAPHICS,"Picture","Smoothing",
     "How the picture is scaled to the window: on blends pixels, off keeps hard edges."},
    {"video.dithering",PSX_SEC_GRAPHICS,"Picture","Dithering",
     "The console's dither pattern. Off shows true colour; Fine dithers at the internal resolution.","off=Off (true colour)|on=Console|fine=Fine"},
    {"video.fmv_filter",PSX_SEC_GRAPHICS,"Picture","Movie filtering",
     "How the original movies are scaled up. This does not add detail.","nearest=Nearest|bilinear=Bilinear|sharp=Sharp|bicubic=Bicubic"},
    {"video.crt_filter",PSX_SEC_GRAPHICS,"CRT look","CRT filter",
     "A period TV look. Off shows the picture unfiltered.","raw=Off|crt=CRT|composite=Composite|trinitron=Trinitron"},
    {"video.scanlines",PSX_SEC_GRAPHICS,"CRT look","Scanlines","Dark gaps between display lines, like an old TV."},
    {"video.scanline_strength",PSX_SEC_GRAPHICS,"CRT look","Scanline strength","How dark the gaps are.",nullptr,"video.scanlines"},

    {"audio.spu_hq",PSX_SEC_AUDIO,"Sound","Enhanced audio","A higher quality mix. The difference can be subtle."},
    {"audio.buffer_ms",PSX_SEC_AUDIO,"Sound","Audio buffer","In milliseconds. Raise it if the sound crackles; lower it for less delay."},

    {"controller.select_shortcuts",PSX_SEC_CONTROLS,"More","Select button shortcuts",
     "Hold Select on the controller with another button to reach the menu and other shortcuts."},
    {"video.low_latency_input",PSX_SEC_CONTROLS,"More","Lower input delay",
     "Reads the controller again just before each picture is shown."},
    {"controller.anti_deadzone",PSX_SEC_CONTROLS,"More","Analog anti-deadzone",
     "Makes up for a deadzone the game has of its own. 0 is off."},
    {"controller.mouse_sensitivity",PSX_SEC_CONTROLS,"More","PS1 Mouse sensitivity","For games that take the PlayStation Mouse."},
    {"controller.mouse_capture",PSX_SEC_CONTROLS,"More","Capture PS1 Mouse pointer","Keeps the pointer inside the game's window."},
    {"controller.experimental_jogcon_force_feedback_invert",PSX_SEC_CONTROLS,"More","Invert JogCon force feedback",
     "For a JogCon that pushes the wrong way."},

    {"video.rewind",PSX_SEC_SYSTEM,"While you play","Rewind","Step back through play with the Rewind hotkey."},
    {"video.rewind_depth",PSX_SEC_SYSTEM,"While you play","Rewind buffer",
     "How many moments are kept.","50=50 moments|100=100 moments|150=150 moments|200=200 moments","video.rewind"},
    {"video.rewind_interval",PSX_SEC_SYSTEM,"While you play","Rewind interval",
     "How often a moment is kept. Shorter is smoother; longer reaches further back.",
     "1=Every frame|4=Every 4 frames|8=Every 8 frames|12=Every 12 frames|15=Every 15 frames","video.rewind"},
    {"video.fast_boot",PSX_SEC_SYSTEM,"Starting up","Skip PlayStation intro",
     "Leaves out the console's boot animation. The rest of its start-up still runs."},
    {"memcard.dir",PSX_SEC_CARDS,"Memory cards","Default card folder",
     "Where memory cards are kept, unless a card has a file of its own."},

    {"video.bios_hle",PSX_SEC_ADVANCED,"Console","Fast BIOS calls",
     "Answers the console's system calls directly instead of running the BIOS's own code for them."},
    {"runtime.bios_hle_keep_intro",PSX_SEC_ADVANCED,"Console","Keep the intro with fast calls",
     "Plays the boot animation even with Fast BIOS calls on.",nullptr,"video.bios_hle"},
    {"video.dynamic_resolution",PSX_SEC_ADVANCED,"Automatic resolution","Automatic resolution",
     "Lowers the internal resolution when frames would be missed. A fixed Internal resolution turns this off."},
    {"video.dynamic_resolution_min",PSX_SEC_ADVANCED,"Automatic resolution","Lowest resolution",
     "Never goes below this.","native=Native|720p=720p|1080p=1080p|1440p=1440p|4k=4K|display=Match display","video.dynamic_resolution"},
    {"video.match_display_max_lines",PSX_SEC_ADVANCED,"Automatic resolution","Highest display lines","A ceiling on the resolution, in lines.",
     "0=No limit|720=720|1080=1080|1440=1440|2160=2160|2880=2880|4320=4320"},
    {"video.supersample",PSX_SEC_ADVANCED,"Automatic resolution","Supersampling","Draws larger than shown, then scales down.",
     "1=Off|1.5=1.5x|2=2x|3=3x|4=4x"},
    {"video.supersample_disable_at_lines",PSX_SEC_ADVANCED,"Automatic resolution","Stop supersampling at",
     "Leaves supersampling out on displays with this many lines or more.",
     "0=Never|720=720|1080=1080|1440=1440|2160=2160|2880=2880|4320=4320"},
    {"video.pgxp_cpu_mode",PSX_SEC_ADVANCED,"PGXP tuning","CPU propagation","Follows precise positions through the game's own maths."},
    {"video.pgxp_culling",PSX_SEC_ADVANCED,"PGXP tuning","Precise culling",
     "Decides which polygons face away using precise positions. This can change what the game itself works out.",nullptr,kPsxPgxp},
    {"video.pgxp_tolerance",PSX_SEC_ADVANCED,"PGXP tuning","Tolerance","How far a precise position may be from the original. -1 is no limit."},
    {"video.pgxp_position_fallback",PSX_SEC_ADVANCED,"PGXP tuning","Position fallback","Looks a lost position up by where it is on screen."},
    {"video.pgxp_preserve_projection",PSX_SEC_ADVANCED,"PGXP tuning","Preserve projection",""},
    {"video.pgxp_depth_buffer",PSX_SEC_ADVANCED,"PGXP tuning","Depth buffer",""},
    {"video.pgxp_depth_threshold",PSX_SEC_ADVANCED,"PGXP tuning","Depth threshold","",nullptr,"video.pgxp_depth_buffer"},
    {"video.pgxp_color_correction",PSX_SEC_ADVANCED,"PGXP tuning","Color correction",""},
    {"video.pgxp_seam",PSX_SEC_ADVANCED,"PGXP tuning","Seam correction","Closes thin gaps between polygons.","off=Off|fine=Fine|wide=Wide"},
    {"video.texture_window_batching",PSX_SEC_ADVANCED,"Rendering","Texture-window batching","Draws repeating textures in fewer steps."},
    {"video.accurate_blending",PSX_SEC_ADVANCED,"Rendering","Accurate blending","See-through effects as the console draws them."},
    {"video.texture_lod",PSX_SEC_ADVANCED,"Rendering","Texture mipmaps","Steadier textures in the distance.","off=Off|mipmap=On"},
    {"video.anisotropic_filtering",PSX_SEC_ADVANCED,"Rendering","Anisotropic filtering",
     "Sharper textures seen at a slant.","1=Off|2=2x|4=4x|8=8x|16=16x"},
    {"video.fmv_chroma_smoothing",PSX_SEC_ADVANCED,"Rendering","Movie color smoothing","Softens the blocky colour of the original movies."},
    {"video.bloom",PSX_SEC_ADVANCED,"Rendering","Bloom","A glow around bright things, 0 to 2. 0 is off."},
    {"video.post_shader",PSX_SEC_ADVANCED,"Rendering","Effect file (.pfx)","Your own effect over the finished picture."},
    {"video.fov_scale",PSX_SEC_ADVANCED,"Rendering","Projection scale","Widens or narrows the game's view. 1 is the original."},
};
static const PsxRowSpec* psx_row_spec(const char* id) {
    for (const auto& row:kPsxRows) if (!strcmp(row.id,id)) return &row;
    return nullptr;
}
static int psx_row_section(LauncherModel* m,const PsxRowSpec& row) {
    if (row.section!=PSX_SEC_CARDS) return row.section;
    const auto* prof=(const SystemProfile*)m->profile;
    return shell_on() && prof && prof->save.kind==SAVE_MEMCARD ? PSX_SEC_CARDS : PSX_SEC_SYSTEM;
}
static const char* psx_row_label(const char* id) {
    const auto* row=psx_row_spec(id);
    return row ? row->label : id;
}

static void psx_heading(const char* text) { eyebrow_tracked(ui_text(text)); }
/* A group of rows inside a page: capitals where there is no handwriting. */
static void psx_subgroup(const char* label) {
    std::string text=ui_text(label);
    if (!g_shell_kicker_sm) for (char& c:text) c=(char)std::toupper((unsigned char)c);
    psx_heading(text.c_str());
    g_psx_group=ui_text(label);   // as the search names it
}
static bool psx_option_headed(const RecompLauncherCModFeature& f, const RecompLauncherCModOption& o) {
    return o.group[0] && strcmp(o.group,f.group) && strcmp(o.group,f.name);
}

static bool psx_set(LauncherModel* m,const RecompLauncherCModFeature& f,const char* id,const char* value) {
    const auto* p=m->mods;
    if (p->feature_set_option && p->feature_set_option(p->ctx,f.package_id,f.id,id,value)) return true;
    mod_note_error(m);
    return false;
}
// "On" or "Off" beside a switch, so its state reads without looking for the tick.
static void psx_on_off(bool on) {
    ImGui::SameLine(0,px(12.0f));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(col(on ? g_th->text : g_th->text_muted),"%s",ui_text(on ? "On" : "Off"));
}
static bool psx_switch(const char* label,bool* on) {
    row_label_right(label,*g_th,ImGui::GetFrameHeight());
    const bool changed=ImGui::Checkbox("##switch",on);
    psx_on_off(*on);
    return changed;
}
/* A dropdown over "value=What it says|...". Returns the value picked. */
static std::string psx_choice(const char* label,const char* choices,const char* current,
                              const std::function<bool(const char*)>& offered) {
    std::vector<std::pair<std::string,std::string>> list;
    for (const char* c=choices;*c;) {
        const char* end=strchr(c,'|'); if (!end) end=c+strlen(c);
        const char* is=(const char*)memchr(c,'=',end-c);
        const std::string value(c,is);
        if (offered(value.c_str())) list.push_back({value,ui_text(std::string(is+1,end).c_str())});
        c=*end ? end+1 : end;
    }
    std::string shown=current,picked;
    for (const auto& item:list) if (item.first==current) shown=item.second;
    const float w=settings_fit_w(label,*g_th,0,true);
    row_label_right(label,*g_th,w);
    ImGui::SetNextItemWidth(w);
    if (ImGui::BeginCombo("##choice",shown.c_str())) {
        for (const auto& item:list) {
            const bool selected=item.first==current;
            if (ImGui::Selectable(item.second.c_str(),selected)) picked=item.first;
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return picked;
}
/* PGXP is two settings with one job. One row holds all four states, so a player
 * who wants only half of it can still have that. */
static void psx_pgxp_row(LauncherModel* m,const RecompLauncherCModFeature& f,const RecompLauncherCModOption& models) {
    RecompLauncherCModFeature tf{}; RecompLauncherCModOption textures{};
    const bool both=psx_find_option(m,kPsxSettingsPackage,nullptr,kPsxPgxpTextures,tf,textures);
    const bool a=!strcmp(models.value,"true"),b=both && !strcmp(textures.value,"true");
    const std::string now=!both ? (a ? "on" : "off") : a ? (b ? "on" : "models") : b ? "textures" : "off";
    const std::string next=psx_choice(psx_row_label(kPsxPgxp),"off=Off|on=On|models=Models only|textures=Textures only",now.c_str(),
        [&](const char* v) { return both || !strcmp(v,"off") || !strcmp(v,"on"); });
    if (next.empty() || next==now) return;
    psx_set(m,f,kPsxPgxp,next=="on" || next=="models" ? "true" : "false");
    if (both) psx_set(m,tf,kPsxPgxpTextures,next=="on" || next=="textures" ? "true" : "false");
}
/* One of the host's settings, with the table's name, help and choices. */
static void psx_setting_row(LauncherModel* m,const PsxRowSpec& row,const RecompLauncherCModFeature& f,
                            const RecompLauncherCModOption& host) {
    RecompLauncherCModOption o=host;
    std::snprintf(o.label,sizeof o.label,"%s",ui_text(row.label));
    std::string tip=ui_text(row.tip);
    bool greyed=o.disabled!=0;
    if (row.needs) {
        RecompLauncherCModFeature nf{}; RecompLauncherCModOption need{};
        if (psx_find_option(m,kPsxSettingsPackage,nullptr,row.needs,nf,need) && !strcmp(need.value,"false")) {
            greyed=true;
            if (!tip.empty()) tip+="\n\n";
            tip+=std::string(ui_text("Greyed out because this is off:"))+" "+ui_text(psx_row_label(row.needs))+".";
        }
    }
    std::snprintf(o.description,sizeof o.description,"%s",tip.c_str());
    g_psx_row_tip=tip;
    ImGui::PushID(row.id);
    ImGui::BeginDisabled(greyed || !launcher_model_can_open_mods(m));
    bool help_on_control=true;
    if (!strcmp(row.id,kPsxPgxp)) psx_pgxp_row(m,f,o);
    else if (row.choices) {
        const std::string next=psx_choice(o.label,row.choices,o.value,
            [&](const char* value) { return psx_choice_has(m,f,o,value); });
        if (!next.empty() && next!=o.value) psx_set(m,f,o.id,next.c_str());
    } else if (!strcmp(row.id,"video.scanline_strength")) {
        static float dragging=-1.0f;
        float value=dragging>=0.0f ? dragging : (float)std::strtod(o.value,nullptr)*100.0f;
        const float w=settings_fit_w(o.label,*g_th,0,false);
        row_label_right(o.label,*g_th,w);
        ImGui::SetNextItemWidth(w);
        if (ImGui::SliderFloat("##strength",&value,0.0f,100.0f,"%.0f%%")) dragging=value;
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            char next[24]; std::snprintf(next,sizeof next,"%.2f",std::clamp(value,0.0f,100.0f)/100.0f);
            psx_set(m,f,o.id,next);
            dragging=-1.0f;
        }
    } else if (o.type==RECOMP_MOD_OPTION_BOOLEAN) {
        bool on=!strcmp(o.value,"true");
        if (psx_switch(o.label,&on) && psx_set(m,f,o.id,on ? "true" : "false") &&
            m->has_bios && m->bios_verify_for_rom_cb) launcher_model_refresh_bios_status(m);
        help_on_control=false;   // the item is the word beside the switch
    } else { draw_mod_feature_option(m,f,o); help_on_control=false; }
    if (help_on_control && !tip.empty() &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled|ImGuiHoveredFlags_DelayNormal)) row_tooltip(tip.c_str());
    ImGui::EndDisabled();
    ImGui::PopID();
}
/* The host's settings in one group of one section, in the table's order.
 * With draw false, only counts them. */
static int psx_rows(LauncherModel* m,int section,const char* group,bool draw=true) {
    int count=0;
    for (const auto& row:kPsxRows) {
        if (psx_row_section(m,row)!=section || strcmp(row.group,group) || launcher_theme_game_hides_setting(row.id)) continue;
        RecompLauncherCModFeature f{}; RecompLauncherCModOption o{};
        if (!psx_find_option(m,kPsxSettingsPackage,nullptr,row.id,f,o) || o.device_option) continue;
        ++count;
        if (draw) psx_setting_row(m,row,f,o);
    }
    return count;
}
static void psx_group_rows(LauncherModel* m,int section,const char* group) {
    if (!psx_rows(m,section,group,false)) return;
    psx_subgroup(group);
    psx_rows(m,section,group);
}
/* What a newer host offers and the table does not place yet. */
static void psx_other_rows(LauncherModel* m) {
    const auto* p=m->mods;
    if (!p || !p->feature_count || !p->feature_get || !p->feature_option_get) return;
    bool headed=false;
    for (int i=0,n=p->feature_count(p->ctx);i<n;++i) {
        RecompLauncherCModFeature f{};
        if (!p->feature_get(p->ctx,i,&f) || strcmp(f.package_id,kPsxSettingsPackage)) continue;
        for (int j=0;j<f.option_count;++j) {
            RecompLauncherCModOption o{};
            if (!p->feature_option_get(p->ctx,f.package_id,f.id,j,&o) || o.device_option || psx_row_spec(o.id) ||
                !strcmp(o.id,kPsxPgxpTextures) || launcher_theme_game_hides_setting(o.id)) continue;
            if (!headed) psx_subgroup("Other");
            headed=true;
            g_psx_row_tip=o.description;
            ImGui::BeginDisabled(!launcher_model_can_open_mods(m));
            draw_mod_feature_option(m,f,o);
            ImGui::EndDisabled();
        }
    }
}
static void psx_package_group(LauncherModel* m,const char* package) {
    const auto* p=m->mods;
    if (!p || !p->feature_count || !p->feature_get || !p->feature_option_get) return;
    for (int i=0,n=p->feature_count(p->ctx);i<n;++i) {
        RecompLauncherCModFeature f{};
        if (!p->feature_get(p->ctx,i,&f) || strcmp(package,f.package_id)) continue;
        ImGui::PushID(f.package_id); ImGui::PushID(f.id);
        if (ImGui::CollapsingHeader(ui_text(f.name),ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::BeginDisabled(!launcher_model_can_open_mods(m));
            bool enabled=f.enabled!=0;
            const bool pgxp=!strcmp(package,"psx.enhancement.pgxp");
            row_label_right(pgxp?"CPU/culling add-on":"Enabled",*g_th,ImGui::GetFrameHeight());
            if (ImGui::Checkbox("##enabled",&enabled)) change_mod_feature(m,f,enabled);
            if (pgxp && ImGui::IsItemHovered()) ImGui::SetTooltip("The visual vertex and texture corrections work independently. This add-on also enables its saved CPU propagation and precise-culling options. Precise culling can change game math.");
            ImGui::BeginDisabled(!f.enabled);
            for (int j=0;j<f.option_count;++j) {
                RecompLauncherCModOption o{};
                if (p->feature_option_get(p->ctx,f.package_id,f.id,j,&o) && !o.device_option) draw_mod_feature_option(m,f,o);
            }
            ImGui::EndDisabled(); ImGui::EndDisabled();
            if (f.status[0] && ImGui::IsItemHovered()) ImGui::SetTooltip("%s",f.status);
        }
        ImGui::PopID(); ImGui::PopID();
    }
}
/* The title's own Display switches ([shell] display_mods): one row per feature,
 * then its options while it is on. The Mods page leaves these packages out, so
 * each has one control; the saved choice is the mod's own either way. */
static void psx_title_display_mods(LauncherModel* m) {
    const auto* p=m->mods;
    if (!p || !p->feature_count || !p->feature_get || !p->feature_enable) return;
    for (int i=0,n=p->feature_count(p->ctx);i<n;++i) {
        RecompLauncherCModFeature f{};
        if (!p->feature_get(p->ctx,i,&f) || !launcher_theme_game_display_mod(f.package_id) ||
            !launcher_mod_feature_listed(p,&f)) continue;
        ImGui::PushID(f.package_id); ImGui::PushID(f.id);
        ImGui::BeginDisabled(!launcher_model_can_open_mods(m));
        bool enabled=f.enabled!=0;
        g_psx_row_tip=f.description;
        if (f.status[0]) g_psx_row_tip+=std::string("\n\n")+f.status;
        if (psx_switch(f.name,&enabled)) change_mod_feature(m,f,enabled);
        if (f.enabled && p->feature_option_get && p->feature_set_option)
            for (int j=0;j<f.option_count;++j) {
                RecompLauncherCModOption o{};
                if (!p->feature_option_get(p->ctx,f.package_id,f.id,j,&o) || o.device_option) continue;
                g_psx_row_tip=o.description;
                draw_mod_feature_option(m,f,o);
            }
        ImGui::EndDisabled();
        ImGui::PopID(); ImGui::PopID();
    }
}
/* Options of the title's own mods that are really settings ([shell]
 * general_mods). They sit under System > While you play and nowhere else; the
 * mod keeps its switch on the Mods page, and they are greyed while it is off. */
static int psx_title_general_mods(LauncherModel* m,bool draw=true) {
    const auto* p=m->mods;
    if (!p || !p->feature_count || !p->feature_get || !p->feature_option_get || !p->feature_set_option) return 0;
    int count=0;
    for (int i=0,n=p->feature_count(p->ctx);i<n;++i) {
        RecompLauncherCModFeature f{};
        if (!p->feature_get(p->ctx,i,&f) || !launcher_theme_game_general_mod(f.package_id) ||
            !launcher_mod_feature_listed(p,&f)) continue;
        ImGui::PushID(f.package_id); ImGui::PushID(f.id);
        ImGui::BeginDisabled(!launcher_model_can_open_mods(m) || !f.enabled);
        for (int j=0;j<f.option_count;++j) {
            RecompLauncherCModOption o{};
            if (!p->feature_option_get(p->ctx,f.package_id,f.id,j,&o) || o.device_option) continue;
            ++count;
            if (!draw) continue;
            if (!f.enabled) {
                const std::string why=std::string(ui_text("Greyed out because this is off on the Mods page:"))+" "+ui_text(f.name)+".";
                std::snprintf(o.description,sizeof o.description,"%s",(std::string(o.description)+"\n\n"+why).c_str());
            }
            g_psx_row_tip=o.description;
            draw_mod_feature_option(m,f,o);
        }
        ImGui::EndDisabled();
        ImGui::PopID(); ImGui::PopID();
    }
    return count;
}
/* A host that lists its own resolutions gets a native Internal resolution row
 * instead of the resolution package. */
static void draw_psx_picture_controls(LauncherModel* m) {
    if (!launcher_model_internal_resolution_offered(m)) psx_package_group(m,"psx.enhancement.internal-resolution");
}
/* Skip launcher is a Settings row where the PSX shell is on, not a checkbox in
 * the footer. */
static bool psx_owns_skip_launcher(const LauncherModel* m) {
    const auto* prof=m ? (const SystemProfile*)m->profile : nullptr;
    return shell_on() && prof && prof->id && !strcmp(prof->id,"psx");
}
static void psx_display_part(LauncherModel* m,const LauncherTheme& th,int part) {
    g_psx_display_part=part;
    draw_display_controls(m,th);
    g_psx_display_part=PSX_DISPLAY_PART_ALL;
}
/* The hotkeys and the finer input settings. On the shell's Controls page; a
 * section of Settings in a launcher without one. */
static void psx_controls_body(LauncherModel* m,const LauncherTheme& th) {
    psx_subgroup("While you play");
    g_psx_section_title="Hotkeys";   // the heading above says it
    if (g_psx_rows_found)   // a grid of buttons, not rows: found as one thing
        g_psx_rows_found->push_back({ui_text("Hotkeys"),ui_text("The keys that work while you play."),g_psx_group,g_psx_found_section});
    draw_hotkeys_controls(m,th);
    g_psx_section_title="Controls";
    g_psx_row_rule_next=false;
    const bool native=avail_input(m)!=0;
    if (!native && !psx_rows(m,PSX_SEC_CONTROLS,"More",false)) return;
    psx_subgroup("More");
    if (native) { g_psx_section_title="Input"; draw_input_controls(m,th); g_psx_section_title="Controls"; }
    psx_rows(m,PSX_SEC_CONTROLS,"More");
}
static bool psx_section_shown(LauncherModel* m,int section) {
    (void)m;
    return section!=PSX_SEC_CONTROLS || !shell_on();   // the shell has a Controls page
}
static bool g_psx_preset_card=false;   // the presets are beside the rows
static void psx_section_body(LauncherModel* m,const LauncherTheme& th,int section) {
    switch (section) {
    case PSX_SEC_DISPLAY:
        psx_display_part(m,th,PSX_DISPLAY_PART_SCREEN);
        break;
    case PSX_SEC_GRAPHICS:
        if (!g_psx_preset_card) draw_psx_presets(m);
        psx_subgroup("Picture");
        psx_display_part(m,th,PSX_DISPLAY_PART_GRAPHICS);
        psx_rows(m,section,"Picture");
        psx_package_group(m,"psx.enhancement.image-filtering");
        psx_group_rows(m,section,"CRT look");
        psx_package_group(m,"psx.enhancement.crt-filter");
        if (launcher_model_renderer_offered(m)) {
            psx_subgroup("Hardware");
            psx_display_part(m,th,PSX_DISPLAY_PART_RENDERER);
        }
        break;
    case PSX_SEC_AUDIO:
        draw_audio_controls(m,th);
        if (m->num_languages>0) psx_group_rows(m,section,"Sound");   // the language group came last
        else psx_rows(m,section,"Sound");
        psx_package_group(m,"psx.enhancement.enhanced-audio");
        break;
    case PSX_SEC_CONTROLS: psx_controls_body(m,th); break;
    case PSX_SEC_SYSTEM: {
        if (psx_title_general_mods(m,false) || psx_rows(m,section,"While you play",false)) {
            psx_subgroup("While you play");
            psx_title_general_mods(m);
            psx_rows(m,section,"While you play");
        }
        psx_package_group(m,"psx.feature.rewind");
        const bool skip_row=psx_owns_skip_launcher(m) && (!s_host_controls || !s_host_controls->hide_skip_launcher);
        if (skip_row || psx_rows(m,section,"Starting up",false)) {
            psx_subgroup("Starting up");
            psx_rows(m,section,"Starting up");
            bool skip=m->s.skip_launcher!=0;
            if (skip_row && psx_switch("Skip launcher",&skip)) launcher_model_request_skip_toggle(m);
        }
        psx_group_rows(m,section,"Memory cards");
        break;
    }
    case PSX_SEC_ADVANCED:
        psx_subgroup("Console");
        g_psx_section_title="System";   // the shared card's own heading
        draw_system_controls(m,th);
        g_psx_section_title=kPsxSectionNames[section];
        psx_rows(m,section,"Console");
        psx_group_rows(m,section,"Automatic resolution");
        psx_group_rows(m,section,"PGXP tuning");
        psx_package_group(m,"psx.enhancement.pgxp");
        psx_subgroup("Rendering");
        psx_display_part(m,th,PSX_DISPLAY_PART_THREADS);
        psx_rows(m,section,"Rendering");
        psx_other_rows(m);
        break;
    default: break;
    }
}

// ---- The page --------------------------------------------------------------
/* A page laid out as tabs across the top and one column of rows: Settings and
 * Mods. Each page keeps its own chosen tab. */
struct PsxTabs {
    const char* id;             // names the page's windows
    int section=0;
    int last_frame=-2;
    int shown_section=-1;
};
static bool psx_tab(const char* label,bool selected,const LauncherTheme& th) {
    const char* text=ui_text(label);
    ImFont* font=g_shell_bold ? g_shell_bold : ImGui::GetFont();
    ImGui::PushFont(font);
    const ImVec2 size=ImGui::CalcTextSize(text);
    const ImVec2 p=ImGui::GetCursorScreenPos();
    const float h=px(38.0f);
    ImGui::PushID(label);
    const bool clicked=ImGui::InvisibleButton("##tab",ImVec2(size.x,h));
    const float lit=ui_motion::fade(ImGui::GetItemID(),selected||ImGui::IsItemHovered()||ImGui::IsItemFocused());
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const ImVec4 a=col(th.text_muted),b=col(th.text);
    ImGui::GetWindowDrawList()->AddText(ImVec2(p.x,p.y+(h-size.y)*0.5f-px(2.0f)),
        ImGui::GetColorU32(ImVec4(a.x+(b.x-a.x)*lit,a.y+(b.y-a.y)*lit,a.z+(b.z-a.z)*lit,a.w+(b.w-a.w)*lit)),text);
    ImGui::PopID();
    ImGui::PopFont();
    return clicked;
}
struct PsxTabsPage {
    const char *kicker,*title;                  // the shell's page title
    const char* search_hint=nullptr;            // null: no search box
    char* search=nullptr; size_t search_size=0;
    const char* note=nullptr;                   // one quiet line above the rows
    std::function<float(int)> side_w;           // a card beside a tab's rows: its width, 0 for none
    std::function<void(int)> side;
};
/* names: one entry per tab, null for one left out. Every visit opens on the
 * first one, and `body` draws the chosen tab's rows. */
template <typename Body>
static void draw_psx_tabs(PsxTabs& page,const LauncherTheme& th,const std::vector<const char*>& names,
                          const PsxTabsPage& look,Body&& body) {
    int first=-1;
    for (size_t i=0;i<names.size() && first<0;++i) if (names[i]) first=(int)i;
    if (first<0) return;
    int& section=page.section;
    const int frame=ImGui::GetFrameCount();
    // Page just opened: start at the first tab, and put the line straight there.
    const bool appeared=frame!=page.last_frame+1;
    if (appeared) section=first;
    page.last_frame=frame;
    if (section<0 || section>=(int)names.size() || !names[section]) section=first;

    if (shell_on()) shell_page_title(th,ui_text(look.kicker),ui_text(look.title));
    ImGui::PushID(page.id);
    ImGui::PushStyleColor(ImGuiCol_ChildBg,ImVec4(0,0,0,0));
    const float full=ImGui::GetContentRegionAvail().x;
    const float gap=px(28.0f),search_w=look.search ? std::min(px(280.0f),full*0.3f) : 0.0f;
    // As many lines as the tabs need beside the search box.
    float need=0.0f; int lines=1;
    ImGui::PushFont(g_shell_bold ? g_shell_bold : ImGui::GetFont());
    const float room=full-search_w-(search_w>0.0f ? gap : 0.0f);
    for (const char* name:names) if (name) {
        const float w=ImGui::CalcTextSize(ui_text(name)).x;
        if (need>0.0f && need+w>room) { ++lines; need=0.0f; }
        need+=w+gap;
    }
    ImGui::PopFont();
    const ImVec2 bar=ImGui::GetCursorPos();
    ImGui::BeginChild((std::string(page.id)+"_nav").c_str(),ImVec2(room,px(42.0f)*lines),0,ImGuiWindowFlags_NoScrollbar);
    {
        const int was=section;
        float x=0.0f,y=0.0f,sel_x=0.0f,sel_y=0.0f,sel_w=0.0f;
        for (int i=0;i<(int)names.size();++i) {
            if (!names[i]) continue;
            ImGui::PushFont(g_shell_bold ? g_shell_bold : ImGui::GetFont());
            const float w=ImGui::CalcTextSize(ui_text(names[i])).x;
            ImGui::PopFont();
            if (x>0.0f && x+w>room) { x=0.0f; y+=px(42.0f); }
            ImGui::SetCursorPos(ImVec2(x,y));
            if (i==was) { sel_x=x; sel_y=y; sel_w=w; }
            if (psx_tab(names[i],i==was,th)) section=i;
            x+=w+gap;
        }
        const ImVec2 wp=ImGui::GetWindowPos();
        const float lx=ui_motion::glide(ImGui::GetID("##psx-tab-x"),sel_x,appeared);
        const float lw=ui_motion::glide(ImGui::GetID("##psx-tab-w"),sel_w,appeared);
        const float ly=wp.y+sel_y+px(35.0f);
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(wp.x+lx,ly),ImVec2(wp.x+lx+lw,ly+px(3.0f)),imcol(th.accent),px(1.5f));
    }
    ImGui::EndChild();
    const float after=ImGui::GetCursorPosY();
    if (look.search) {
        ImGui::SetCursorPos(ImVec2(bar.x+full-search_w,bar.y+px(2.0f)));
        ImGui::SetNextItemWidth(search_w);
        ImGui::InputTextWithHint("##search",ui_text(look.search_hint),look.search,look.search_size);
        ImGui::SetCursorPos(ImVec2(bar.x,after));
    }
    const float side_w=look.side_w ? look.side_w(section) : 0.0f;
    const float rows_w=full-(side_w>0.0f ? side_w+px(32.0f) : 0.0f);
    const ImVec2 top=ImGui::GetCursorPos();
    ImGui::BeginChild((std::string(page.id)+"_body").c_str(),ImVec2(rows_w,0));
    // One scroll for every tab: a new tab starts at its top.
    if (page.shown_section!=section) { if (page.shown_section>=0) ImGui::SetScrollY(0.0f); page.shown_section=section; }
    // The new tab's rows fade up into place.
    const float section_in=ui_motion::ease_out(ui_motion::intro(ImGui::GetID("##psx-section-intro"),(ImGuiID)section));
    if (section_in<1.0f) ImGui::SetCursorPosY(ImGui::GetCursorPosY()+(1.0f-section_in)*px(8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha,ImGui::GetStyle().Alpha*(0.2f+0.8f*section_in));
    ImGui::PushID(section);
    // One column, never so wide that a name drifts far from its control. It
    // starts in from the window's edge so a lit row has room around it.
    const float inset=px(th.spacing_sm);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX()+inset);
    const float column_w=std::min(ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ScrollbarSize-inset,px(860.0f));
    ImGui::BeginChild((std::string(page.id)+"_column").c_str(),ImVec2(column_w,0),ImGuiChildFlags_AutoResizeY);
    psx_rows_begin(names[section]);
    if (look.note) {
        ImGui::TextColored(col(th.text_muted),"%s",ui_text(look.note));
        ImGui::Dummy(ImVec2(0,px(4.0f)));
    }
    body(section);
    psx_rows_end();
    ImGui::Dummy(ImVec2(0,px(8.0f)));
    ImGui::EndChild();
    ImGui::PopID();
    ImGui::PopStyleVar();
    ImGui::EndChild();
    if (side_w>0.0f) {
        ImGui::SetCursorPos(ImVec2(top.x+rows_w+px(32.0f),top.y+px(6.0f)));
        ImGui::PushStyleColor(ImGuiCol_ChildBg,col(th.panel));
        ImGui::BeginChild((std::string(page.id)+"_side").c_str(),ImVec2(side_w,0),
                          ImGuiChildFlags_Borders|ImGuiChildFlags_AutoResizeY);
        look.side(section);
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
    ImGui::PopStyleColor();
    ImGui::PopID();
}

// ---- Settings search ---------------------------------------------------------
static char g_psx_search[64];
/* Draws every tab once where nobody sees it and notes the rows, so the search
 * covers exactly what the page shows, the rows recomp-ui draws included. */
static std::vector<PsxFoundRow> psx_all_rows(LauncherModel* m,const LauncherTheme& th) {
    std::vector<PsxFoundRow> rows;
    const int section=g_psx_found_section;
    const char* title=g_psx_section_title;
    const std::string group=g_psx_group;
    const ImVec2 at=ImGui::GetCursorPos();
    ImGui::SetCursorPosX(at.x-px(200.0f));   // left of the column, where it is clipped away
    ImGui::BeginChild("##psx_every_row",ImVec2(1,1),0,ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoNav);
    g_psx_rows_found=&rows;
    for (int i=0;i<PSX_SEC_COUNT;++i) {
        g_psx_found_section=i; g_psx_group.clear(); g_psx_section_title=kPsxSectionNames[i];
        psx_section_body(m,th,i);
    }
    g_psx_rows_found=nullptr;
    ImGui::EndChild();
    ImGui::SetCursorPos(at);
    g_psx_found_section=section; g_psx_section_title=title; g_psx_group=group;
    g_psx_open_row=0; g_psx_row_rule_next=false;
    return rows;
}
static bool psx_text_has(const std::string& text,const char* find) {
    const size_t n=strlen(find);
    for (size_t i=0;i+n<=text.size();++i) {
        size_t k=0;
        while (k<n && std::tolower((unsigned char)text[i+k])==std::tolower((unsigned char)find[k])) ++k;
        if (k==n) return true;
    }
    return false;
}
/* The rows that match, each with where it is. Pressing one goes there. */
static void psx_search_results(LauncherModel* m,const LauncherTheme& th,PsxTabs& page) {
    int shown=0;
    // By name first, then by the group's name or what the help says.
    const auto rows=psx_all_rows(m,th);
    for (int pass=0;pass<2;++pass) for (size_t i=0;i<rows.size();++i) {
        const auto& row=rows[i];
        const bool named=psx_text_has(row.label,g_psx_search);
        if (pass ? named || !(psx_text_has(row.tip,g_psx_search) || psx_text_has(row.group,g_psx_search)) : !named) continue;
        ++shown;
        const bool elsewhere=!psx_section_shown(m,row.section);
        ImGui::PushID((int)i);
        const float w=settings_fit_w(row.label.c_str(),th,0,false);
        g_psx_row_tip=row.tip;
        row_label_right(row.label.c_str(),th,w);
        std::string where=ui_text(kPsxSectionNames[row.section]);
        if (!row.group.empty() && !elsewhere) where+=std::string(" > ")+row.group;
        if (ImGui::Button(where.c_str(),ImVec2(w,0))) {
            g_psx_goto_row=row.label; g_psx_goto_until=ImGui::GetTime()+2.0;
            g_psx_search[0]=0;
            if (elsewhere) psx_open_controls_page(m);
            else page.section=row.section;
        }
        ImGui::PopID();
    }
    if (!shown) ImGui::TextColored(col(th.text_muted),"%s",ui_text("No setting by that name."));
}
static void psx_preset_side(LauncherModel* m) {
    const auto& th=*g_th;
    const int selected=psx_current_preset(m);
    if (g_shell_bold) ImGui::PushFont(g_shell_bold);
    ImGui::TextUnformatted(ui_text("Picture preset"));
    if (g_shell_bold) ImGui::PopFont();
    ImGui::Spacing();
    std::string words=ui_text("Faithful looks as it did on a PlayStation. Best is sharper and steadier.");
    const std::string mods=psx_preset_mod_names(m);
    if (!mods.empty()) words+=std::string(" ")+ui_text("It also turns on")+" "+mods+".";
    ImGui::PushStyleColor(ImGuiCol_Text,col(th.text_muted));
    ImGui::TextWrapped("%s",words.c_str());
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0,px(6.0f)));
    ImGui::BeginDisabled(!psx_preset_available(m));
    const float w=ImGui::GetContentRegionAvail().x;
    for (int best=0;best<2;++best) {
        const bool on=selected==best;
        if (on) {
            ImGui::PushStyleColor(ImGuiCol_Button,col(th.accent));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,col(th.accent));
            ImGui::PushStyleColor(ImGuiCol_Text,col(th.accent_text));
        }
        if (ImGui::Button(ui_text(best ? "Best" : "Faithful"),ImVec2(w,px(40.0f)))) psx_apply_preset(m,best!=0);
        if (on) ImGui::PopStyleColor(3);
    }
    ImGui::EndDisabled();
    if (selected<0) ImGui::TextColored(col(th.text_muted),"%s",ui_text("Yours is a mix of your own."));
}
static void draw_psx_settings_page(LauncherModel* m,const LauncherTheme& th) {
    static PsxTabs page{"psx_settings"};
    if (ImGui::GetFrameCount()!=page.last_frame+1) g_psx_search[0]=0;
    std::vector<const char*> names(PSX_SEC_COUNT,nullptr);
    for (int i=0;i<PSX_SEC_COUNT;++i) if (psx_section_shown(m,i)) names[i]=kPsxSectionNames[i];
    PsxTabsPage look;
    look.kicker="Make it yours"; look.title="Settings";
    look.search_hint="Search settings"; look.search=g_psx_search; look.search_size=sizeof g_psx_search;
    look.note="Changes count the next time you press Play.";
    const float full=ImGui::GetContentRegionAvail().x;
    look.side_w=[&](int section) {
        g_psx_preset_card=section==PSX_SEC_GRAPHICS && !g_psx_search[0] && full>=px(1000.0f);
        return g_psx_preset_card ? px(280.0f) : 0.0f;
    };
    look.side=[&](int) { psx_preset_side(m); };
    g_psx_row_strong=true;
    draw_psx_tabs(page,th,names,look,[&](int section) {
        if (g_psx_search[0]) psx_search_results(m,th,page);
        else psx_section_body(m,th,section);
    });
    g_psx_row_strong=false;
    g_psx_preset_card=false;
}
/* The shell's Controls page: what used to be spread over Settings. */
static void draw_psx_controls_panel(LauncherModel* m,const LauncherTheme& th) {
    if (begin_panel("psx_controls_more",0,false)) {
        g_psx_row_strong=true;
        psx_rows_begin("Controls");
        psx_controls_body(m,th);
        psx_rows_end();
        g_psx_row_strong=false;
    }
    end_panel();
}
/* The shell's Memory Cards page: the default folder, under the cards. */
static float psx_cards_row_height(LauncherModel* m) {
    return psx_rows(m,PSX_SEC_CARDS,"Memory cards",false) ? ImGui::GetFrameHeightWithSpacing()+px(14.0f) : 0.0f;
}
static void draw_psx_cards_row(LauncherModel* m) {
    g_psx_row_strong=true;
    psx_rows_begin("Memory cards");
    psx_rows(m,PSX_SEC_CARDS,"Memory cards");
    psx_rows_end();
    g_psx_row_strong=false;
}
