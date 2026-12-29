/* Device page only. The BDK reports FullCAP and DesignCap in mAh.
 * Keep the valid gauge readings visible even when the ratio is unusable. */
#pragma once

static int capacity_valid23(int mah){
    return mah>0 && mah<10000;
}

static void battery_text23(int full,int design,char *health,char *capacities){
    int have_full=capacity_valid23(full),have_design=capacity_valid23(design);
    if(!have_full || !have_design){
        strcpy(health,"未知");
        if(have_full)s_printf(capacities,"%d / -- mAh",full);
        else if(have_design)s_printf(capacities,"-- / %d mAh",design);
        else strcpy(capacities,"未知");
        return;
    }
    s_printf(capacities,"%d / %d mAh",full,design);
    /* DesignCap can still describe the old cell after a replacement. */
    if(full>design)strcpy(health,"无法估算");
    else if(full*100<design)strcpy(health,"<1%");
    else s_printf(health,"%d%%",full*100/design);
}

static void battery_note23(int full,int design,char *note){
    if(!capacity_valid23(full)||!capacity_valid23(design)){
        strcpy(note,"未获取完整的容量数据，暂时无法估算电池健康度。");
    }else if(full<=design){
        strcpy(note,"电池健康按满充与设计容量估算。SD 卡容量以当前文件系统为准。");
    }else{
        /* Show the ratio separately, rounded to one decimal place. */
        int tenths=(full*1000+design/2)/design;
        if(tenths==1000)strcpy(note,"满充容量略高于电量计记录的设计容量，本次不估算健康度。");
        else s_printf(note,"满充容量约为电量计设计容量的 %d.%d%%。更换电芯后，原设计容量可能不再适用。",tenths/10,tenths%10);
    }
}
