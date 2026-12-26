/* Optional offline training capture. Never replace the live navigation grid.
   BF4_ROUTE_SURVEY = x z radius spacing, in world metres. */
static void bp_survey_tick(void){
    static NavGrid *grid;
    static unsigned serial;
    static char path[MAX_PATH];
    if(!g_nav || g_navBuilding || g_navLevel!=current_level())return;
    if(serial!=g_nav->serial){
        if(grid){nav_free(grid);grid=NULL;}
        serial=g_nav->serial;
        char cfg[96];float x,z,r,c;
        DWORD n=GetEnvironmentVariableA("BF4_TRIAL_STOP",path,sizeof path);
        if(n<5 || n>=sizeof path-16 || strcmp(path+n-4,"stop"))return;
        strcpy(path+n-4,"survey.bin");
        n=GetEnvironmentVariableA("BF4_ROUTE_SURVEY",cfg,sizeof cfg);
        if(!n || n>=sizeof cfg || sscanf(cfg,"%f%f%f%f",&x,&z,&r,&c)!=4 ||
           !isfinite(x+z+r+c) || r<8 || r>96 || c<.4f || c>1.5f || r/c>144)return;
        grid=nav_create(g_navName,x-r,z-r,x+r,z+r,c);
        bot_log("survey: scanning %.1f %.1f radius %.1f resolution %.2f",x,z,r,c);
    }
    if(grid && nav_build_step(grid,nav_ray_build,2600,2.0)){
        bot_log("survey: %dx%d saved=%d",grid->w,grid->h,nav_save(grid,path));
        nav_free(grid);grid=NULL;
    }
}
