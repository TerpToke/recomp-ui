// PSX Mods page: laid out as PSX Settings is (draw_psx_tabs), so the two
// read as one launcher. The mods' own groups are the tabs. A
// mod is a row with its switch in the control column, what it does underneath,
// and its options as rows of their own, greyed while it is off. "Manage" holds
// what is about the packages rather than the game: adding one, turning
// everything off, versions, credits and removal. The host's provider still
// owns every value.

static const char kPsxModsManage[]="Manage";

// Hosts without features (packages only) keep the shared page.
static bool psx_mods_page(const LauncherModel* m) {
    const auto* prof=m ? (const SystemProfile*)m->profile : nullptr;
    const auto* p=m ? m->mods : nullptr;
    return prof && prof->id && !std::strcmp(prof->id,"psx") &&
           p && p->feature_count && p->feature_get && p->feature_enable;
}

// Tools for looking into the game go after the mods that change it.
static int psx_mod_group_rank(const std::string& group) {
    return group=="Advanced" ? 2 : group=="Diagnostics" ? 1 : 0;
}

// Small print under a row, kept to the label column so the controls stay clear.
static void psx_mod_note(const char* text,const ImVec4& color) {
    if (!text || !text[0]) return;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+settings_label_width()-px(g_th->spacing_sm));
    ImGui::PushStyleColor(ImGuiCol_Text,color);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
}

static void psx_mod_source(const char* name,const char* url,const LauncherTheme& th) {
    if (!url[0]) return;
    ImGui::TextColored(col(th.text_muted),"%s",ui_text("Source: "));
    ImGui::SameLine(0,0);
    ImGui::TextLinkOpenURL(name[0] ? name : ui_text("Project page"),url);
}

// A mod's name in the page's full text colour: it heads the rows under it.
static void psx_mod_row(const char* name,const LauncherTheme& th,float control_w) {
    g_psx_row_strong=true;
    row_label_right(name,th,control_w);
    g_psx_row_strong=false;
}

static void psx_mod_options(LauncherModel* m,const RecompLauncherCModFeature& f) {
    const auto* p=m->mods;
    if (!p->feature_option_get || !p->feature_set_option) return;
    if (launcher_theme_game_general_mod(f.package_id)) {   // one home for each option
        if (f.option_count) psx_mod_note(ui_text("Its choices are in Settings > System."),col(g_th->text_muted));
        return;
    }
    // Greyed while the mod is off, so the player sees what it offers.
    ImGui::BeginDisabled(!f.enabled);
    std::string heading;
    for (int i=0;i<f.option_count;++i) {
        RecompLauncherCModOption o{};
        // Device options live on the Controls page.
        if (!p->feature_option_get(p->ctx,f.package_id,f.id,i,&o) || o.device_option) continue;
        const std::string next=psx_option_headed(f,o) ? o.group : "";
        if (next!=heading && !next.empty()) psx_subgroup(next.c_str());
        heading=next;
        g_psx_row_tip=o.description;
        draw_mod_feature_option(m,f,o);
    }
    ImGui::EndDisabled();
}

static std::string psx_mod_group(const RecompLauncherCModFeature& f) { return f.group[0] ? f.group : "General"; }

// ---- pictures beside a mod ([mods] picture) --------------------------------------
// Read from the player's own disc once it is verified, or art the build ships.
struct PsxModPictures {
    std::string disc=" ";
    LauncherTexture tex[LAUNCHER_MOD_PICTURES]{};
};
static PsxModPictures g_psx_mod_pictures;
static void psx_mod_pictures_poll(LauncherModel* m) {
    auto& have=g_psx_mod_pictures;
    const std::string disc=shell_disc_needed(m) ? std::string() : std::string(m->rom_full);
    if (disc==have.disc) return;
    have.disc=disc;
    const auto* list=launcher_theme_game_mod_pictures();
    PsxDisc* d=disc.empty() ? nullptr : psx_disc_open(disc.c_str());
    for (int i=0;i<list->count;++i) {
        const auto& p=list->picture[i];
        launcher_texture_free(&have.tex[i]);
        have.tex[i]=LauncherTexture{};
        if (!p.disc) { have.tex[i]=launcher_texture_load(asset((std::string("assets/")+p.file).c_str()).c_str()); continue; }
        if (!d) continue;
        std::vector<uint8_t> file(p.size),rgba((size_t)p.w*(size_t)p.h*4u);
        if (psx_disc_read_file(d,p.file,p.offset,file.data(),file.size())==file.size() &&
            psx_bs_decode(file.data(),file.size(),p.w,p.h,rgba.data())) have.tex[i]=launcher_texture_from_rgba(rgba.data(),p.w,p.h);
    }
    if (d) psx_disc_close(d);
}
static std::vector<int> psx_mod_pictures(const char* package) {
    std::vector<int> found;
    const auto* list=launcher_theme_game_mod_pictures();
    for (int i=0;i<list->count;++i) if (g_psx_mod_pictures.tex[i].id && !strcmp(list->picture[i].package,package)) found.push_back(i);
    return found;
}
void shell_corners(ImDrawList* dl,const LauncherTheme& th,ImVec2 a,ImVec2 b);
/* The pointed-at mod's pictures, or the first on this tab that has any: one at
 * a time, each easing into the next. */
static void psx_mod_side(LauncherModel* m,const std::string& group) {
    const auto* p=m->mods;
    RecompLauncherCModFeature shown{}; std::vector<int> pictures;
    for (int i=0,n=p->feature_count(p->ctx);i<n;++i) {
        RecompLauncherCModFeature f{};
        if (!p->feature_get(p->ctx,i,&f) || group!=psx_mod_group(f) || !launcher_mod_feature_listed(p,&f)) continue;
        auto has=psx_mod_pictures(f.package_id);
        if (has.empty()) continue;
        const bool pointed=g_psx_card_now.id==std::string("mod:")+f.package_id;
        if (pointed || pictures.empty()) { shown=f; pictures=has; }
        if (pointed) break;
    }
    if (pictures.empty()) return;
    const auto& th=*g_th;
    const auto* list=launcher_theme_game_mod_pictures();
    ImDrawList* dl=ImGui::GetWindowDrawList();
    const float w=ImGui::GetContentRegionAvail().x-px(12.0f);
    const double each=5.0,now=ui_motion::reduced() ? 0.0 : ImGui::GetTime();
    const size_t at=(size_t)(now/each)%pictures.size();
    const auto& tex=g_psx_mod_pictures.tex[pictures[at]];
    // A still fills a 4:3 screen, whatever its pixels; shipped art keeps its shape.
    const auto shape=[&](int i) {
        const auto& t=g_psx_mod_pictures.tex[i];
        return list->picture[i].disc || t.h<=0 ? 4.0f/3.0f : (float)t.w/(float)t.h;
    };
    const float h=w/shape(pictures[0]);
    ImGui::SetCursorPos(ImVec2(ImGui::GetCursorPosX()+px(6.0f),ImGui::GetCursorPosY()+px(6.0f)));
    const ImVec2 a=ImGui::GetCursorScreenPos(),b(a.x+w,a.y+h);
    ImGui::Dummy(ImVec2(w,h+px(8.0f)));
    dl->AddImage(tid(tex),a,b);
    if (pictures.size()>1 && !ui_motion::reduced()) {
        const float left=(float)(each-std::fmod(now,each));
        if (left<0.8f) {   // the next one comes up over it
            const float k=ui_motion::ease_out(1.0f-left/0.8f);
            dl->AddImage(tid(g_psx_mod_pictures.tex[pictures[(at+1)%pictures.size()]]),a,b,ImVec2(0,0),ImVec2(1,1),imcol(lng_rgba(1,1,1,1),k));
            ui_motion::mark_busy();
        }
    }
    shell_corners(dl,th,a,b);
    ImGui::PushFont(g_shell_kicker_sm ? g_shell_kicker_sm : ImGui::GetFont());
    ImGui::TextColored(col(th.accent2),"%s",ui_text(shown.name));
    ImGui::PopFont();
    if (list->picture[pictures[0]].disc) ImGui::TextColored(col(th.text_muted),"%s",ui_text("Read from your disc"));
}
static bool psx_mod_group_pictured(LauncherModel* m,const std::string& group) {
    const auto* p=m->mods;
    for (int i=0,n=p->feature_count(p->ctx);i<n;++i) {
        RecompLauncherCModFeature f{};
        if (p->feature_get(p->ctx,i,&f) && group==psx_mod_group(f) && launcher_mod_feature_listed(p,&f) &&
            !psx_mod_pictures(f.package_id).empty()) return true;
    }
    return false;
}

static void psx_mod_feature(LauncherModel* m,const LauncherTheme& th,const RecompLauncherCModFeature& f) {
    const auto* p=m->mods;
    ImGui::PushID(f.package_id); ImGui::PushID(f.id);
    bool enabled=f.enabled!=0;
    g_psx_row_owner=std::string("mod:")+f.package_id;
    psx_mod_row(f.name,th,ImGui::GetFrameHeight());
    if (ImGui::Checkbox("##enabled",&enabled)) change_mod_feature(m,f,enabled);
    psx_on_off(enabled);
    // The description belongs to the name: closer to it than a new row would be.
    ImGui::SetCursorPosY(ImGui::GetCursorPosY()-ImGui::GetStyle().ItemSpacing.y);
    psx_mod_note(f.description,col(th.text_muted));
    if (const char* tag=mod_channel_tag(f.channel)) {
        const std::string note=std::string(tag)+": "+mod_channel_blurb(f.channel);
        psx_mod_note(note.c_str(),col(mod_channel_color(f.channel,th)));
    }
    if (f.author[0]) draw_linkified_mod_author(f.author,f.author_links,f.author_link_count,th);
    psx_mod_source(f.source_name,f.source_url,th);

    // No hairline between a mod and its own rows, and room before the next mod.
    g_psx_row_rule_next=false;
    ImGui::Indent(px(16.0f));
    if (m->dashboard_quick_controls && p->feature_set_quick) {
        bool quick=f.quick!=0;
        row_label_right("Show in Quick Mods",th,ImGui::GetFrameHeight());
        if (ImGui::Checkbox("##quick",&quick) &&
            !p->feature_set_quick(p->ctx,f.package_id,f.id,quick ? 1 : 0)) mod_note_error(m);
    }
    if (f.camera_controls && f.enabled) {
        row_label_right("3D camera controls",th,px(230));
        if (ImGui::Button(ui_text("Review Camera Bindings"))) launcher_model_open_config(m,0);
    }
    RecompLauncherCModFeature display{};
    if (!std::strcmp(f.id,"inputs") && diagnostic_sibling(p,f,"osd",&display)) {
        bool on=display.enabled!=0;
        row_label_right("Input Display",th,ImGui::GetFrameHeight());
        if (ImGui::Checkbox("##input_display",&on)) change_mod_feature(m,display,on);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",display.description);
    }
    psx_mod_options(m,f);
    // Shown while the mod is off too: it may need its files before it can go on.
    draw_mod_feature_files(m,th,f);
    draw_mod_feature_diagnostics(m,th,f);
    g_psx_row_owner.clear();
    ImGui::Unindent(px(16.0f));
    ImGui::Dummy(ImVec2(0,px(4.0f)));
    g_psx_row_rule_next=true;
    ImGui::PopID(); ImGui::PopID();
}

static void psx_mod_package(LauncherModel* m,const LauncherTheme& th,const RecompLauncherCModPackage& package) {
    const auto* p=m->mods;
    ImGui::PushID(package.id);
    const float width=settings_fit_w(package.name,th,0,true);
    psx_mod_row(package.name,th,width);
    const int versions=p->version_count && p->version_get && p->select_version
        ? p->version_count(p->ctx,package.id) : 0;
    if (versions>1) {
        ImGui::SetNextItemWidth(width);
        if (ImGui::BeginCombo("##version",package.version)) {
            for (int i=0;i<versions;++i) {
                RecompLauncherCModVersion version{};
                if (!p->version_get(p->ctx,package.id,i,&version)) continue;
                if (ImGui::Selectable(version.version,version.selected!=0) &&
                    !p->select_version(p->ctx,package.id,version.version)) mod_note_error(m);
                if (version.selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",ui_text("Select an installed version (rollback)"));
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(col(th.text_muted),"%s",package.version);
    }
    if (package.has_error) psx_mod_note(package.status,col(th.warn));
    psx_mod_note(package.description,col(th.text_muted));
    if (package.author[0])
        draw_linkified_mod_author(package.author,package.author_links,package.author_link_count,th);
    psx_mod_source(package.source_name,package.source_url,th);
    if (package.license[0]) ImGui::TextColored(col(th.text_muted),"License: %s",package.license);
    if (package.removable) {
        if (ImGui::Button(ui_text("Remove"))) ImGui::OpenPopup("Remove mod package?");
        if (ImGui::BeginPopupModal("Remove mod package?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Remove %s %s from this installation?",package.name,package.version);
            if (ImGui::Button(ui_text("Cancel"),ImVec2(px(110),0))) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if (ImGui::Button(ui_text("Remove"),ImVec2(px(110),0))) {
                if (!p->remove_package || !p->remove_package(p->ctx,package.id,package.version)) mod_note_error(m);
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
}

static void psx_mods_manage(LauncherModel* m,const LauncherTheme& th) {
    const auto* p=m->mods;
    const float width=settings_fit_w("Add a mod",th,0,false);
    if (p->install_archive) {
        const std::string extension=p->archive_extension && p->archive_extension[0] ? p->archive_extension : ".psxmod";
        const std::string description=p->archive_description && p->archive_description[0]
            ? p->archive_description : "PSXRecomp mod package (.psxmod)";
        row_label_right("Add a mod",th,width);
        if (ImGui::Button((std::string(ui_text("Install"))+" "+extension).c_str(),ImVec2(width,0)))
            ui_pick_file(m,ui_text("Install Mod Package"),{"*"+extension},description.c_str(),[m,p](const char* path) {
                if (!path) return;
                if (!p->install_archive(p->ctx,path)) mod_note_error(m);
                else std::snprintf(m->mod_status,sizeof m->mod_status,"%s",
                                   ui_text("Package installed. Changes apply when you press PLAY."));
            });
    }
    row_label_right("Turn every mod off",th,width);
    if (ImGui::Button(ui_text("Disable all"),ImVec2(width,0))) disable_all_mod_features(m);
    if (!p->package_count || !p->package_get) return;
    bool headed=false;
    for (int i=0;i<p->package_count(p->ctx);++i) {
        RecompLauncherCModPackage package{};
        if (!p->package_get(p->ctx,i,&package) || !launcher_mod_package_listed(p,package.id) ||
            launcher_settings_group(package.id)) continue;
        if (!headed) psx_subgroup("Installed");
        headed=true;
        psx_mod_package(m,th,package);
    }
}

static void draw_psx_mods_tabs(LauncherModel* m,const LauncherTheme& th) {
    if (m->setup_preparing) return;
    const auto* p=m->mods;
    // The same features the shared page lists, under the same groups.
    std::vector<ModFeatureListItem> features;
    for (int i=0,n=p->feature_count(p->ctx);i<n;++i) {
        ModFeatureListItem item{};
        item.index=i;
        if (p->feature_get(p->ctx,i,&item.feature) && launcher_mod_feature_listed(p,&item.feature) &&
            !nested_input_display(p,item.feature) && !launcher_settings_group(item.feature.package_id))
            features.push_back(item);
    }
    std::stable_sort(features.begin(),features.end(),mod_feature_less);
    std::vector<std::string> groups;
    const auto group_of=psx_mod_group;
    for (const auto& item:features)
        if (std::find(groups.begin(),groups.end(),group_of(item.feature))==groups.end())
            groups.push_back(group_of(item.feature));
    std::stable_sort(groups.begin(),groups.end(),[](const std::string& a,const std::string& b) {
        return psx_mod_group_rank(a)<psx_mod_group_rank(b);
    });

    // A search box only once there is something to search through.
    PsxTabsPage look;
    look.kicker="Change how it plays"; look.title="Mods";
    if (features.size()>10 || m->mod_search[0]) {
        look.search_hint="Search mods"; look.search=m->mod_search; look.search_size=sizeof m->mod_search;
    }
    const bool searching=m->mod_search[0]!=0;

    std::vector<const char*> names;
    if (searching) names.push_back("Results");
    else for (const auto& group:groups) names.push_back(group.c_str());
    names.push_back(kPsxModsManage);
    const int manage=(int)names.size()-1;

    psx_mod_pictures_poll(m);
    const float full=ImGui::GetContentRegionAvail().x;
    look.side_w=[&](int section) {
        return shell_on() && !searching && section!=manage && full>=px(1000.0f) && psx_mod_group_pictured(m,groups[section])
            ? std::min(px(380.0f),full*0.3f) : 0.0f;
    };
    look.side=[&](int section) { psx_mod_side(m,groups[section]); };

    static PsxTabs page{"psx_mods"};
    draw_psx_tabs(page,th,names,look,[&](int section) {
        if (m->mod_status[0]) {
            ImGui::PushStyleColor(ImGuiCol_Text,col(th.warn));
            ImGui::TextWrapped("%s",m->mod_status);
            ImGui::PopStyleColor();
            ImGui::Spacing();
        }
        if (section==manage) { psx_mods_manage(m,th); return; }
        int drawn=0;
        for (const auto& item:features) {
            if (searching ? !mod_feature_text_matches(m->mod_search,item.feature)
                          : group_of(item.feature)!=groups[section]) continue;
            psx_mod_feature(m,th,item.feature);
            ++drawn;
        }
        if (!drawn) ImGui::TextColored(col(th.text_muted),"%s",ui_text("No matching mods."));
        if (!searching && m->psx_default_settings && launcher_model_can_open_mods(m) && psx_reset_button(groups[section].c_str()))
            for (const auto& item:features) if (group_of(item.feature)==groups[section]) psx_reset_mod(m,item.feature);
    });
}
