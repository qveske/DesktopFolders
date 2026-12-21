#pragma once
// 24 material, 25 font, 26 scale, 27 border, 28 icon, 29 gap,
// 30 fill, 31 ink, 32 outline, 33 shadow, 34 explicit color flags.
static INT_PTR CALLBACK StudioProc(HWND w,UINT msg,WPARAM wp,LPARAM){
    static bool loading;
    if(msg==WM_INITDIALOG){
        loading=true;
        SetWindowTextW(w,T(L"Конструктор темы · предпросмотр на столе",L"Theme studio · live desktop preview").c_str());
        if(ru){
            const wchar_t* labels[]={L"Материал",L"Шрифт",L"Масштаб текста",L"Толщина рамки",L"Значки панели",L"Интервал сетки",L"Фон",L"Текст",L"Рамка",L"Тень текста",L"Сбросить",L"Отмена"};
            int ids[]={501,502,503,504,505,506,410,411,412,413,414,IDCANCEL};
            for(int j=0;j<12;j++)SetDlgItemTextW(w,ids[j],labels[j]);
        }
        auto combo=[&](int id,std::initializer_list<const wchar_t*> names){
            for(auto name:names)SendDlgItemMessageW(w,id,CB_ADDSTRING,0,(LPARAM)name);
        };
        combo(401,{ru?L"Из темы":L"Theme",ru?L"Матовый":L"Matte",ru?L"Градиент":L"Gradient",ru?L"Стекло":L"Glass"});
        combo(402,{L"Default",L"Segoe UI",L"Consolas",L"Arial",L"Georgia",L"Tahoma"});
        combo(403,{L"100%",L"85%",L"95%",L"105%",L"115%"});
        combo(404,{L"Default",L"0 px",L"1 px",L"2 px",L"3 px"});
        combo(405,{L"48 px",L"32 px",L"40 px",L"52 px",L"56 px"});
        combo(406,{L"Default",L"+4 px",L"+8 px",L"+12 px",L"+16 px"});
        for(int j=0;j<6;j++)SendDlgItemMessageW(w,401+j,CB_SETCURSEL,opt[24+j],0);
        CheckDlgButton(w,413,opt[33]);loading=false;return TRUE;
    }
    if(msg==WM_CLOSE){EndDialog(w,IDCANCEL);return TRUE;}
    if(msg!=WM_COMMAND||loading)return FALSE;
    int id=LOWORD(wp);
    if(id==IDCANCEL||id==IDOK){EndDialog(w,id);return TRUE;}
    if(id>=401&&id<=406&&HIWORD(wp)==CBN_SELCHANGE)opt[24+id-401]=(int)SendDlgItemMessageW(w,id,CB_GETCURSEL,0,0);
    else if(id>=410&&id<=412){
        int k=id-410;static COLORREF custom[16]{};
        CHOOSECOLORW cc{sizeof cc};cc.hwndOwner=w;cc.lpCustColors=custom;cc.Flags=CC_FULLOPEN|CC_RGBINIT;
        cc.rgbResult=opt[30+k];if(ChooseColorW(&cc)){opt[30+k]=cc.rgbResult;opt[34]|=1<<k;}
    }else if(id==413)opt[33]=IsDlgButtonChecked(w,413)==BST_CHECKED;
    else if(id==414){
        std::fill(opt+24,opt+35,0);
        for(int j=401;j<=406;j++)SendDlgItemMessageW(w,j,CB_SETCURSEL,0,0);
        CheckDlgButton(w,413,0);
    }else return FALSE;
    RefreshSelection();return TRUE;
}
static void Studio(){
    int before[11];std::copy(opt+24,opt+35,before);
    CloseAllPanels();
    if(DialogBoxW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(301),mainWnd,StudioProc)!=IDOK)
        std::copy(before,before+11,opt+24);
    else Save();
    RefreshSelection();
}
