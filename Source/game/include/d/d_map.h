#ifndef D_MAP_H
#define D_MAP_H

#include "d/d_drawlist.h"
#include "JSystem/JUtility/JUTAssert.h"
#include "JSystem/JUtility/JUTTexture.h"
#include "d/d_stage.h"

class fopAc_ac_c;
struct stage_map_info_class;

const int AGB_POINT_TYPE_NUM = 21;
const int DSP_ENABLE_BOTH_SIZE = 3;

struct map_dt_c {
    u16 field_0x0;
    u16 field_0x2;
    u8 field_0x4[0x6 - 0x4];
    u8 field_0x6;
    u8 field_0x7[0xC - 0x7];
    int field_0xc;
    u8 field_0x10[0x30 - 0x10];
    u8 field_0x30;
    u8 field_0x31;
    u8 field_0x32;
    u8 field_0x33;
    u32 field_0x34;
    int field_0x38;
};

// fake name
struct dMap_CollectPoint {
    f32 field_0x0;
    f32 field_0x4;
    f32 field_0x8;
    s16 field_0xc;
    s8 field_0xe;
    u8 field_0xf;
    u8 field_0x10;
    u8 field_0x11;
    u8 field_0x12;
    u8 field_0x13;
    u8 field_0x14;
    u8 field_0x15;
    s8 field_0x16;
    u8 field_0x17;
};

// The sea chart's island check points, read as they are from /res/FmapDat/FmapDat.bin (issue #14).
// TARGET_PC the count and the positions are BE(T), and the sectors s8: char is unsigned on ARM, so
// the western and northern sectors (-3..-1) matched no grid. With the count read in host order (0)
// no sector found its island: the 1000 x 1000 zoom stayed empty and the 200 x 200 one kept the
// screen's first island (Forsaken Fortress). On the GameCube BE(T) is T and char is signed.
struct FmapChkPnt {
    /* 0x0 */ s8 mSectorX;
    /* 0x1 */ s8 mSectorY;
    /* 0x2 */ BE(s16) field_0x2;
    /* 0x4 */ BE(s16) field_0x4;
    /* 0x6 */ u8 field_0x6;
}; // Size: 0x8

// fake name
struct dMap_FmapChkPnt {
    BE(u32) field_0x0;
    FmapChkPnt field_0x4[];
};

// An image on the screen: a piece of the small map's frame, the sign beside it.
class dMap_2DMtMapSpcl_c : public dDlst_base_c {
public:
    virtual ~dMap_2DMtMapSpcl_c() {}
    void init(const ResTIMG* i_img, const GXColor& i_color);
    void setScroll(f32 s, f32 t, f32 sw, f32 tw);
    void setPos(s16, s16, s16, s16);
    virtual void draw();

    const ResTIMG* mImage;
    GXColor mColor;
    f32 mS, mT, mSw, mTw;   // The part of the image: where it starts, how much
    s16 mLeft, mTop, mRight, mBottom;
};

// The picture of a room in full size, which is put together from tiles of 8 x 8 texels.
class dMap_2DAGBScrDsp_c {
public:
    void setImage(const ResTIMG*, map_dt_c*);
    void setScale(f32, f32);
    // The part of it in a window of this size (at most 120 texels wide and high) as one image, and where in that image
    // the window lies: left, top, right, bottom. Null: nothing to show. Colours come times their alpha.
    const native::Image* compose(f32 width, f32 height, f32* place) const;

    map_dt_c* getMapDt() { return field_0x4; }
    int getMapDtSize() { return field_0x38; }
    void setCenterPos(f32 p0, f32 p1) {
        field_0x44 = p0;
        field_0x48 = p1;
    }

    map_dt_c* field_0x4;
    const ResTIMG* mImg;    // native::ImageTiles
    int field_0x38;
    f32 field_0x44;         // The texel in the middle of the window
    f32 field_0x48;
    f32 mScaleX;
    f32 mScaleY;
};

class dMap_RoomInfo_c {
public:
    dMap_RoomInfo_c() {}
    ~dMap_RoomInfo_c() {}
    u8 getRoomDspFloorNo(u8, int);
    dMap_RoomInfo_c* init(dMap_RoomInfo_c*, int);
    u8 getRoomImage(int, u8, int, ResTIMG**, ResTIMG**, map_dt_c**, stage_map_info_class**, u8*);
    BOOL makeRoomDspFloorNoTbl(int);
#if VERSION == VERSION_DEMO
    dMap_RoomInfo_c* roomEntryRoom(int, u8, int, u8, dMap_RoomInfo_c*, s16, s16);
    BOOL Changeimage(u8, u8, int, s16, s16);
#else
    dMap_RoomInfo_c* roomEntryRoom(int, u8, int, u8, dMap_RoomInfo_c*, s16, s16, f32);
    BOOL Changeimage(u8, u8, int, s16, s16, f32);
#endif
    BOOL deleteRoom();
    bool enlagementSizeTextureCordCalc(f32*, f32*, f32*, f32*, f32, f32, f32, f32, f32, f32);
    void roomDrawRoomEnlargementSize(int, int, int, int, f32, f32, f32, f32, u8);
    void roomDrawRoomRealSize(int, int, int, int, f32, f32, f32, f32, f32, f32, u8);

    void clrUseRoom() {}
    void setUseRoom() {}
    void checkUseRoom() {}
    f32 getStageMapInfoCmPDot() { return getStageMapInfoPE()->field_0x30; }
    f32 getStageMapInfoMap0_X0() { return getStageMapInfoPE()->field_0x00; }
    f32 getStageMapInfoMap0_X1() { return getStageMapInfoPE()->field_0x08; }
    f32 getStageMapInfoMap0_Z0() { return getStageMapInfoPE()->field_0x04; }
    f32 getStageMapInfoMap0_Z1() { return getStageMapInfoPE()->field_0x0C; }
    f32 getStageMapInfoMap0_XC() { return getStageMapInfoPE()->field_0x10; }
    f32 getStageMapInfoMap0_ZC() { return getStageMapInfoPE()->field_0x14; }
    f32 getStageMapInfoMap1_X0() { return getStageMapInfoPE()->field_0x18; }
    f32 getStageMapInfoMap1_X1() { return getStageMapInfoPE()->field_0x20; }
    f32 getStageMapInfoMap1_Z0() { return getStageMapInfoPE()->field_0x1C; }
    f32 getStageMapInfoMap1_Z1() { return getStageMapInfoPE()->field_0x24; }
    f32 getStageMapInfoMap1_ZC() { return getStageMapInfoPE()->field_0x2c; }
    f32 getStageMapInfoMap1_XC() { return getStageMapInfoPE()->field_0x28; }
    u8 getStageMapInfoAlpha() { return mStageMapInfoP->field_0x34; }
    void getMapDtP() {}
    u8 getNowDspFloorNo() { return field_0xc; }
    void getMapDtSize() {}
    f32 getMap0ScaleX() { return field_0x18; }
    f32 getMap0ScaleZ() { return field_0x1c; }
    f32 getMap1ScaleX() { return field_0x20; }
    f32 getMap1ScaleZ() { return field_0x24; }
    f32 getMap1Width() { return field_0x28; }
    f32 getMap1Height() { return field_0x2c; }

    u8 getEnableFlg() { return field_0x1; }
    int getRoomNo() { return m_no; }
    stage_map_info_class* getStageMapInfoP() { return mStageMapInfoP; }
    stage_map_info_class* getStageMapInfoPE() {
        JUT_ASSERT(DEMO_SELECT(1129, 1127), mStageMapInfoP != NULL);
        return mStageMapInfoP;
    }
    dMap_RoomInfo_c* getNextRoomInfoP() { return m_next; }

public:
    /* 0x00 */ u8 m_exist;
    /* 0x01 */ u8 field_0x1;
    /* 0x02 */ u8 field_0x2[10];
    /* 0x0C */ u8 field_0xc;
    /* 0x10 */ int m_no;
    /* 0x14 */ int field_0x14;
    /* 0x18 */ f32 field_0x18;
    /* 0x1C */ f32 field_0x1c;
    /* 0x20 */ f32 field_0x20;
    /* 0x24 */ f32 field_0x24;
    /* 0x28 */ f32 field_0x28;
    /* 0x2C */ f32 field_0x2c;
    const ResTIMG* mWhole;  // The whole room or island as one small image
    /* 0x8C */ dMap_2DAGBScrDsp_c field_0x8c;
    /* 0xE4 */ dMap_RoomInfo_c* m_next;
    /* 0xE8 */ stage_map_info_class* mStageMapInfoP;
};

class dMap_RoomInfoCtrl_c {
public:
    bool roomExistenceCheck(int, dMap_RoomInfo_c**);
    dMap_RoomInfo_c* getNextRoomP(dMap_RoomInfo_c*);
#if VERSION == VERSION_DEMO
    dMap_RoomInfo_c* ctrlEntryRoom(int, u8, int, u8, s16, s16);
#else
    dMap_RoomInfo_c* ctrlEntryRoom(int, u8, int, u8, s16, s16, f32);
#endif
    bool deleteRoom(int);
    void ctrlDrawRoomEnlargementSize(int, int, int, int, int, f32, f32, f32, f32, u8);
    void ctrlDrawRoomRealSize(int, int, int, int, int, f32, f32, f32, f32, f32, f32, u8);
    void init();
#if VERSION == VERSION_DEMO
    void checkFloorMoveImageChangeRoom(u8, u8, int, s16, s16);
#else
    void checkFloorMoveImageChangeRoom(u8, u8, int, s16, s16, f32);
#endif

    dMap_RoomInfo_c* getMapRoomInfoP() { return m_info; }
    void setMapRoomInfoP(dMap_RoomInfo_c* i_info) { m_info = i_info; }
    void setRoomValue(int i_num) { m_num = i_num; }

public:
    /* 0x00 */ s32 m_num;
    /* 0x04 */ dMap_RoomInfo_c *m_info;
};

// The small map's window: the picture of the land over the blue of the sea, or of a room over black. (The original
// filled the picture's alpha, painted the land through it and then the rest: three times over the whole window.)
class dMap_2DSQ_c : public dDlst_base_c {
public:
    virtual ~dMap_2DSQ_c() {}
    virtual void draw();

    void init(s32 left, s32 top, s32 width, s32 height, const GXColor& color, u8 alpha);
    // One image on a part of the window ...
    void setImage(const ResTIMG* image, s16 left, s16 top, s16 right, s16 bottom, f32 s0, f32 t0, f32 s1, f32 t1);
    // ... or a part of a picture made of tiles.
    void setTiles(const dMap_2DAGBScrDsp_c* tiles) { mTiles = tiles; }

private:
    s32 mDispLeft, mDispTop, mDispRight, mDispBottom;
    GXColor mColor;         // What lies around the land; its alpha is the whole window's
    const ResTIMG* mImage;
    s32 mLeft, mTop, mRight, mBottom;
    f32 mS0, mT0, mS1, mT1;
    const dMap_2DAGBScrDsp_c* mTiles;
};

// Between these two only the small map's window is painted.
class dMap_2DClip_c : public dDlst_base_c {
public:
    explicit dMap_2DClip_c(bool i_on) : mOn(i_on) {}
    virtual ~dMap_2DClip_c() {}
    virtual void draw();

private:
    bool mOn;
};

class dMap_2DTri_c : public dDlst_base_c {
public:
    virtual ~dMap_2DTri_c() {}
    void init(s16, s16, const GXColor&, f32, f32, s16);
    virtual void draw();
    void setPos(s16, s16);

    void setAlpha(u8 alpha) { mColor.a = alpha; }
    void setAngle(s16 angle) { mAngle = angle; }
    void setScaleX(f32 scaleX) { mScaleX = scaleX; }
    void setScaleY(f32 scaleY) { mScaleY = scaleY; }

    /* 0x04 */ s16 mPosX;
    /* 0x06 */ s16 mPosY;
    /* 0x08 */ GXColor mColor;
    /* 0x0C */ s16 mAngle;
    /* 0x10 */ f32 mScaleX;
    /* 0x14 */ f32 mScaleY;
};

class dMap_2DPoint_c : public dDlst_base_c {
public:
    virtual ~dMap_2DPoint_c() {}
    void init(s16, s16, const GXColor&, u8);
    virtual void draw();

    /* 0x14 */ s16 field_0x14;
    /* 0x16 */ s16 field_0x16;
    /* 0x18 */ GXColor field_0x18;
    /* 0x1C */ u8 field_0x1c;
};

class dMap_2DAGBCursor_c : public dDlst_base_c {
public:
    virtual ~dMap_2DAGBCursor_c() {}
    void init(s16, s16, const GXColor&, u8);
    virtual void draw();

    /* 0x14 */ s16 field_0x14;
    /* 0x16 */ s16 field_0x16;
    /* 0x18 */ GXColor field_0x18;
    /* 0x1C */ u8 field_0x1c;
};

class dMap_2DT2_c : public dDlst_base_c {
public:
    virtual ~dMap_2DT2_c() {}
    virtual void draw();
    void init(const ResTIMG*, f32, f32, f32, f32, u8, u8, u8, f32, f32, s16);

    void setPos(f32 x, f32 y) {
        mPosX = x;
        mPosY = y;
    }
    void setWide(f32 width) { mWidth = width; }
    void setHeight(f32 height) { mHeight = height; }
    void setScaleX(f32 scaleX) { mScaleX = scaleX; }
    void setScaleY(f32 scaleY) { mScaleY = scaleY; }
    void setColorW(GXColor color) { mColorW = color; }
    void setColorB(GXColor color) { mColorB = color; }
    void setRotZ(s16 rotz) { mRotZ = rotz; }

    const ResTIMG* mImage;
    /* 0x24 */ f32 mPosX;
    /* 0x28 */ f32 mPosY;
    /* 0x2C */ f32 mWidth;
    /* 0x30 */ f32 mHeight;
    /* 0x34 */ f32 mScaleX;
    /* 0x38 */ f32 mScaleY;
    /* 0x3C */ GXColor mColorW;
    /* 0x40 */ GXColor mColorB;
    /* 0x54 */ s16 mRotZ;
    /* 0x58 */ u8 field_0x58;   // The image has no alpha
};

// The floors on a dungeon's chart in the pause menu, one below the other, seen through a mask that is soft at both
// ends. A floor's file holds the number of the room at each place; green are the rooms Link has been in, grey those
// that only the chart shows, and the one Link is in glows. (The original changed the image's palette for that.)
class dMap_Dmap_c : public dDlst_base_c {
public:
    dMap_Dmap_c();
    virtual ~dMap_Dmap_c();

    void setAlpha(u8 alpha) { field_0x2b6 = alpha; }
    void setArchive(JKRArchive* i_arc) { mpArc = i_arc; }
    void setMapPos(s16 x, s16 y) {
        field_0x364 = x;
        field_0x366 = y;
    }
    void setMaskPos(s16 x, s16 y) {
        field_0x35c = x;
        field_0x35e = y;
    }

    void setFloorTextureOne(u8);
    void init(s16, s16, s16, s16, s16, s16, s16, s16, s16, u8, u8, u8, u8, u8);
    virtual void draw();

public:
    // How much of each place is a room of one of three kinds, and how much is the light line around the rooms.
    ResTIMG* mRooms[10];
    /* 0x2A0 */ JKRArchive* mpArc;
    /* 0x2A4 */ ResTIMG* mImageP;       // The mask
    /* 0x2A8 */ ResTIMG* mImageSeetP;   // The paper
    /* 0x2AC */ ResTIMG* mImageGridP;
    /* 0x2B0 */ ResTIMG* field_0x2b0;   // What lies around some dungeons, or NULL
    /* 0x2B4 */ u8 field_0x2b4;         // The highest floor
    /* 0x2B5 */ u8 field_0x2b5;         // The lowest
    /* 0x2B6 */ u8 field_0x2b6;         // Alpha
    /* 0x2B8 */ u8 field_0x2b8;         // The room Link is in
    /* 0x2B9 */ u8 field_0x2b9;
    /* 0x2BA */ u8 field_0x2ba;         // Counts the steps of the glow
    /* 0x35C */ s16 field_0x35c;
    /* 0x35E */ s16 field_0x35e;
    /* 0x360 */ s16 field_0x360;
    /* 0x362 */ s16 mMaskHeight;
    /* 0x364 */ s16 field_0x364;
    /* 0x366 */ s16 field_0x366;
    /* 0x368 */ s16 field_0x368;
    /* 0x36A */ s16 field_0x36a;
    /* 0x36C */ s16 field_0x36c;
};

enum {
    dMapIconDisp_NONE_e = 0,
    dMapIconDisp_FREE_e = 1,
    dMapIconDisp_SELF_e = 2,
};

class dMap_c {
public:
    static u8 getMapAlpha() { return mAlpha; }
    static void setMapAlpha(u8 alpha) { mAlpha = alpha; }
    static void setMapDispMode(u8 mode) { mMapDispMode = mode; }
    static u8 getIconDispMode() { return mIconDispMode; }
    static void setIconDispMode(u8 mode) { mIconDispMode = mode; }
    static void setIconFreeAlpha(u8 alpha) { mIconFreeAlpha = alpha; }
    static void setIconSelfAlpha(u8 alpha) { mIconSelfAlpha = alpha; }
    static bool isAGBMapSendStopFlg() { return mAGBMapSendStopFlg; }
    static void setAGBMapSendStopFlg() { mAGBMapSendStopFlg = true; }
    static void clrAGBMapSendStopFlg() { mAGBMapSendStopFlg = false; }
    static void setIconFreePosX(s16 x) { mIconFreePosX = x; }
    static void setIconFreePosY(s16 y) { mIconFreePosY = y; }
    static s16 getMapDspPosLeftUpX() { return mDispPosLeftUpX; }
    static void setMapDispPosLeftUpX(s16 x) { mDispPosLeftUpX = x; }
    static s16 getMapDspPosLeftUpY() { return mDispPosLeftUpY; }
    static void setMapDispPosLeftUpY(s16 y) { mDispPosLeftUpY = y; }
    static s16 getMapDspSizeWidth() { return mDispSizeX; }
    static s16 getMapDspSizeHeight() { return mDispSizeY; }
    static void setIconFreeScale(f32 scale) { mIconFreeScale = scale; }
    static void setIconSelfScale(f32 scale) { mIconSelfScale = scale; }
    static dMap_RoomInfo_c* getNowRoom() { return mNowRoomInfoP; }

    static void isMapDispTypeEnlargementSize() {}
    static void isMapDispTypeRealSize() {}
    static void setMapChgSizeEnlargementSize() {}
    static void setMapChgSizeRealSize() {}

    static void create();
    static BOOL isEnableEnlargementScroll();
    static bool isEnableDispMap();
    static int getKindMapType();
    static void remove();
    static void setImage(int, int, f32);
    static void deleteImage(int);
    static BOOL setNowRoom(int);
    static void mapDrawIconFree(s16, s16, u8);
    static void mapDrawIconSelf(s16, s16, u8);
    static void mapDrawFrame(u8);
    static void mapDrawEnlargementSize(f32, f32, f32, f32, u8);
    static void mapDrawRealSize(f32, f32, u8);
    static void mapAGBSendIslandData();
    static void setPlayerStayAgbMapTypeNow(f32, f32);
    static void agbMapNoSet(u8, u8);
    static void agbMapNoSetCall();
    static BOOL agbIsMsgSend();
    static void agbResetCursor();
    static u16 agbScrollX();
    static u16 agbScrollY();
    static BOOL agbFlashCheck();
    static BOOL agbIsActive();
    static BOOL isInDspArea(f32, f32, bool);
    static void mapAGBSendStatInit();
    static void mapAGBSendMapMain(f32, f32);
    static void calcEnlargementSizeParameter(f32, f32);
    static void calcScissor();
    static void mapMoveAll(f32, f32, int, f32);
    static void mapDrawAll(f32, f32, int, f32);
    static void mapDrawIcon();
#if VERSION == VERSION_DEMO
    static void drawTest_dummy(f32, f32, int, f32);
    static void drawTest(f32, f32, int, f32);
#endif
    static void draw(f32, f32, int, f32);
    static void point2Grid(f32, f32, s8*, s8*);
    static void point2GridAndLocal(f32, f32, s8*, s8*, s16*, s16*);
    static int getCheckPointUseGrid(s8, s8);
    static void getFmapChkPntPrm(int, s8*, s8*, s16*, s16*, u8*);
    static void setFmapChkDtPrm();
    static FmapChkPnt* getFmapChkPntDtPnt(int);
    static void initPoint();
    static void setGbaPoint_ocean(u8, f32, f32, s16, u8, u8, u8, u8);
    static BOOL isPointStayInDspNowRoomAgbScr(s16, s16);
    static void setCollectPoint(u8, u8, f32, f32, f32, s8, s16, u8, u8, u8, u8);
    static void setGbaPoint_dungeon(u8, f32, f32, s16, u8, u8, u8, u8);
    static u8 getPosAgbMapType(f32, f32, bool);
    static void setGbaPoint(u8, f32, f32, s16, u8, u8, u8, u8);
    static void setArriveInfo(f32, f32);
    static void drawPointPlayer(f32, f32, s16);
    static void drawPointEnemy(f32, f32);
    static void drawPointAgbCursor(f32, f32);
    static void drawPointTbox(f32, f32, f32, f32);
    static void drawPointDoor(f32, f32, f32, f32, s16, u8);
    static void drawPointRestart(f32, f32, s16, f32, f32);
    static void drawPointFriend(f32, f32, f32);
    static void drawPointShip(f32, f32, s16, f32, f32);
    static void drawPointGc(u8, f32, f32, f32, s8, s16, u8, u8, u8, u8);
    static void drawPointMain(u8, u8, f32, f32, f32, s8, s16, u8, u8, u8, u8);
    static void drawPointAgb(u8, f32, f32, f32, s8, s16, u8, u8, u8, u8);
    static void getTypeAgbGcFromTypeAcs(u8, u8*, u8*);
    static void drawPointSingle(u8, f32, f32, f32, s8, s16, u8, u8, u8);
    static void drawActorPointMiniMap(fopAc_ac_c*);
    static void mapBufferSendAGB_commonCursor();
    static void mapBufferSendAGB_ocean();
    static void mapBufferSendAGB_dungeon();
    static void mapSetPointAll();
    static void mapBufferSendAGB(int);

    static u8 mAgbSendBuf[];
    static u8 mAgbSendBufIsland[];
    static dMap_RoomInfo_c mRoomInfo[];
    static dMap_2DMtMapSpcl_c mFrameTex[];
    static dMap_2DMtMapSpcl_c mIconFreeTex;
    static dMap_2DMtMapSpcl_c mIconSelfTex;
    static dMap_2DClip_c mClip;
    static dMap_2DClip_c mUnclip;
    static dMap_2DTri_c mCursor;
    static dMap_2DAGBCursor_c mAgbCursor;
    static dMap_2DPoint_c mPoint[];
    static dMap_2DSQ_c m2DSQdraw;
    static dMap_2DT2_c mTbox[];
    static dMap_2DT2_c mDoor[];
    static dMap_2DTri_c mPointRestart;
    static dMap_2DPoint_c mPointFriend[];
    static dMap_2DT2_c mShip;
    static dMap_CollectPoint mCollectPointData[];
    static s8 mCollectPointDataLinkList[];

    static u8 mCompAlpha;
    static u8 mAlpha;
    static u8 mDrawPointCntPlayer;
    static u8 mDrawPointCntEnemy;
    static u8 mDrawPointCntAgbCursor;
    static u8 mTboxNum;
    static u8 mDoorNum;
    static u8 mPointFriendNum;
    static u8 mDrawPointCntShip;
    static u8 mDrawPointRestartCnt;
    static u8 mCollectPointDataCnt;
    static u8 mAGBMapSendStatus;
    static u8 mSetCursorFlg;
    static u8 mMapDispMode;
    static u8 mIconDispMode;
    static u8 mIconFreeAlpha;
    static u8 mIconSelfAlpha;
    static bool mAGBMapSendStopFlg;
    static u8 mMapAGBCursorFlashFrmCnt;
    static u8 mPlayerStayAgbMapTypeNow;
    static u8 mPlayerStayAgbMapTypeOld;
    static s8 mPlGridX;
    static s8 mPlGridY;
    static s8 mPlGridX_Old;
    static s8 mPlGridY_Old;
    static u8 mNowFloorNo;
    static s16 mIconFreePosX;
    static s16 mIconFreePosY;
    static u16 mAGBPointValueC;
    static u16 mAGBPointValueE;
    static u16 mAGBPointValueAll;
    static u16 mAGBPointValueRoomAll;
    static char mAgbSendNowStageName[8];
    static int mAgbSendNowRoomNo;
    static s16 mAgbSendNowDspFloorNo;
    static u8 mAgbSendNowAgbMapType;
    static f32 mEnlargementSizeCenterX;
    static f32 mEnlargementSizeCenterZ;
    static f32 mEnlargementSizeScaleX;
    static f32 mEnlargementSizeScaleZ;
    static u8 mFmapChkPntValue;
    static FmapChkPnt* mFmapChkPntData_p;
    static s16 mDispPosLeftUpX;
    static s16 mDispPosLeftUpY;
    static s16 mDispSizeX;
    static s16 mDispSizeY;
    static int mScissorOrigY;
    static int mScissorOrigX;
    static int mScissorWidth;
    static int mScissorHeight;
    static f32 mIconFreeScale;
    static f32 mIconSelfScale;
    static f32 mNowCenterX;
    static f32 mNowCenterZ;
    static f32 mNowScaleX;
    static f32 mNowScaleZ;
    static u8 mGbaSendMapOceanDt[8];
    static dMap_RoomInfoCtrl_c mRoomInfoCtrl;
    static dMap_RoomInfo_c* mNowRoomInfoP;
};

BOOL dMap_GetTopBottomFloorNo(dStage_dt_c* stag, u8* bottom_p, u8* top_p);
u8 dMap_GetFloorNoForDmap(dStage_dt_c*, int, f32);
u8 dMap_GetFloorNo(dStage_dt_c*, f32);

inline void dMap_drawPoint(u8 param_1, f32 param_2, f32 param_3, f32 param_4, s8 param_5, s16 param_6, u8 param_7, u8 param_8, u8 param_9) {
    dMap_c::drawPointSingle(param_1, param_2, param_3, param_4, param_5, param_6, param_7, param_8, param_9);
}
inline void dMap_drawActorPointMiniMap(fopAc_ac_c* actor) { dMap_c::drawActorPointMiniMap(actor); }
inline bool dMap_isEnableDispMap() { return dMap_c::isEnableDispMap(); }
inline void dMap_mapAGBSendIslandData() { dMap_c::mapAGBSendIslandData(); }

inline u8 dMap_getMapAlpha() { return dMap_c::getMapAlpha(); }
inline void dMap_setMapAlpha(u8 alpha) { return dMap_c::setMapAlpha(alpha); }
inline void dMap_setIconFreeAlpha(u8 alpha) { return dMap_c::setIconFreeAlpha(alpha); }
inline void dMap_setMapDispMode(u8 mode) { return dMap_c::setMapDispMode(mode); }
inline s16 dMap_getMapDispPosLeftUpX() { return dMap_c::getMapDspPosLeftUpX(); }
inline void dMap_setMapDispPosLeftUpX(s16 x) { return dMap_c::setMapDispPosLeftUpX(x); }
inline s16 dMap_getMapDispPosLeftUpY() { return dMap_c::getMapDspPosLeftUpY(); }
inline void dMap_setMapDispPosLeftUpY(s16 y) { return dMap_c::setMapDispPosLeftUpY(y); }
inline void dMap_setIconFreePosX(s16 x) { return dMap_c::setIconFreePosX(x); }
inline void dMap_setIconFreePosY(s16 y) { return dMap_c::setIconFreePosY(y); }
inline void dMap_setIconFreeScale(f32 scale) { return dMap_c::setIconFreeScale(scale); }
inline void dMap_setIconSelfAlpha(u8 alpha) { return dMap_c::setIconSelfAlpha(alpha); }
inline void dMap_setIconSelfScale(f32 scale) { return dMap_c::setIconSelfScale(scale); }
inline void dMap_setIconDispMode(u8 mode) { return dMap_c::setIconDispMode(mode); }

inline int dMap_getCheckPointUseGrid(s8 i_x, s8 i_y) {
    return dMap_c::getCheckPointUseGrid(i_x, i_y);
}
inline void dMap_getFmapChkPntPrm(int i, s8* gx, s8* gy, s16* x, s16* y, u8* prm) {
    dMap_c::getFmapChkPntPrm(i, gx, gy, x, y, prm);
}
inline void dMap_getMapDispSizeHeight() {}
inline void dMap_getMapDispSizeWidth() {}
inline void dMap_isSaveArriveGridUseGridNo(int) {}
inline void dMap_isSaveArriveGridUseGridPos(int, int) {}
inline void dMap_isSaveArriveGrid_UseWorldPos(f32, f32) {}
inline void dMap_onSaveArriveGridUseGridNo(int) {}
inline void dMap_point2Grid(f32 i_x, f32 i_z, s8* i_gridX_p, s8* i_gridY_p) {
    dMap_c::point2Grid(i_x, i_z, i_gridX_p, i_gridY_p);
}

#endif /* D_MAP_H */
