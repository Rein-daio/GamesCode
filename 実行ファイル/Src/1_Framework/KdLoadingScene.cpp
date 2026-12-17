#include "Component/KdGameLoaderComponent.h"
//#include "LoadingUI.h"
#include "KdLoadingScene.h"

void KdLoadingScene::Initialize()
{
    // ÉçÅ[É_Å[
    auto loaderObj = std::make_shared<KdGameObject>();
    loaderObj->SetName("Loader");
    loaderObj->SetParent(nullptr, true);
    //// UI
    //auto ui = std::make_shared<LoadingUI>();
    //ui->Initialize("LoadingUI");
    //AddObject(ui);
}
