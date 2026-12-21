/* Included by launcher.c after the common page helpers. */
#include "networks23.h"

static networks23_t saved_view23;
static lv_obj_t *prefer_buttons23[NETWORKS23_MAX],*forget_buttons23[NETWORKS23_MAX];
static int saved_count23,forget_slot23;
static const char *edit_warning23;
static void saved_page23(void);

static lv_res_t eraseAsk13(lv_obj_t*b){
    (void)b;
    gui_show(saved_page23);
    return LV_RES_INV;
}
static lv_res_t add_network23(lv_obj_t*b){
    (void)b;
    connect_only23(1);
    return LV_RES_INV;
}
static lv_res_t finish_forget23(lv_obj_t*b,const char*t){
    int go=!strcmp(t,"忘记");
    gui_mbox_close(b);
    if(!go)return LV_RES_INV;
    int ok;
    if(forget_slot23<0){
        /* Never turn a transient read error into deletion of a readable list. */
        networks23_t check;
        ok=list_saved23(&check)<0&&network_forget13();
    }else ok=change_saved23(&saved_view23,forget_slot23,1);
    if(!ok)edit_warning23="未能完整移除网络，请检查 SD 卡和当前列表。";
    gui_show(saved_page23);
    return LV_RES_INV;
}
static lv_res_t forget_network23(lv_obj_t*b){
    static const char*labels[]={"\221取消","\221忘记",""};
    char note[210];
    forget_slot23=-1;
    if(saved_count23<0){
        strcpy(note,"无法读取已保存的网络。\n这可能是另一台主机的记录。\n确定忘记这张 SD 卡上的全部网络吗？");
    }else{
        for(int i=0;i<saved_count23;i++)if(forget_buttons23[i]==b)forget_slot23=i;
        if(forget_slot23<0)return LV_RES_OK;
        s_printf(note,"忘记第 %d 个网络？\n%s\n下次连接时需重新输入密码。",
            forget_slot23+1,saved_view23.names[forget_slot23]);
    }
    gui_mbox(note,labels,finish_forget23);
    return LV_RES_OK;
}
static lv_res_t prefer_network23(lv_obj_t*b){
    for(int i=1;i<saved_count23;i++)if(prefer_buttons23[i]==b){
        int ok=change_saved23(&saved_view23,i,0);
        if(!ok)edit_warning23="顺序未保存，请检查 SD 卡和当前列表。";
        gui_show(saved_page23);
        return LV_RES_INV;
    }
    return LV_RES_OK;
}
static void saved_page23(void){
    lv_obj_t*w=page8("管理网络",0);
    gui_set_back(gui_network13);
    saved_count23=list_saved23(&saved_view23);
    const char *warning=edit_warning23;
    edit_warning23=NULL;
    if(saved_count23<0){
        heading8(w,"无法读取网络记录","");
        txt8(w,&gui_font_25,DIM8,"请检查 SD 卡。使用其他主机的卡时，可以选择「仅本次」连接。",52,175);
        lv_obj_t*reset=key8(w,52,266,375,76,forget_network23);
        txt8(reset,&gui_font_25,GOLD8,"忘记全部网络",-1,20);
        footer8(w,warning?warning:"忘记全部网络会移除 SD 卡上的 Wi-Fi 记录。");
        return;
    }
    char count[48];
    s_printf(count,"已保存 %d / %d",saved_count23,NETWORKS23_MAX);
    heading8(w,"Wi-Fi 连接顺序",count);
    if(!saved_count23){
        txt8(w,&gui_font_25,GUI_COL_TEXT,"尚未保存网络",52,218);
        txt8(w,&gui_font_20,DIM8,"点按「添加网络」，输入 Wi-Fi 密码后选择「记住并连接」。",52,274);
    }
    for(int i=0;i<saved_count23;i++){
        int y=150+81*i;
        char number[12];s_printf(number,"%d",i+1);
        txt8(w,&gui_font_25,i?DIM8:MINT8,number,64,y+17);
        txt8(w,&gui_font_20,GUI_COL_TEXT,saved_view23.names[i],116,y+21);
        if(!i)txt8(w,&gui_font_20,MINT8,"首选网络",890,y+21);
        else{
            lv_obj_t*p=prefer_buttons23[i]=key8(w,837,y,182,68,prefer_network23);
            txt8(p,&gui_font_20,BLUE8,"移到首位",-1,20);
        }
        lv_obj_t*f=forget_buttons23[i]=key8(w,1038,y,190,68,forget_network23);
        txt8(f,&gui_font_20,GOLD8,"忘记",-1,20);
    }
    footer8(w,warning?warning:saved_count23==NETWORKS23_MAX?"已保存 5 个网络。添加新网络前，请先忘记一个网络。":
        "自动连接按顺序尝试。成功后移到首位，「仅本次」不改变顺序。");
    lv_obj_t*add=key8(w,996,574,232,64,add_network23);
    txt8(add,&gui_font_20,MINT8,saved_count23==NETWORKS23_MAX?"搜索网络":"添加网络",-1,17);
    lv_group_focus_obj(add);
}
