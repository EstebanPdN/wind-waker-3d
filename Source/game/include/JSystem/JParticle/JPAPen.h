#ifndef JPAPEN_H
#define JPAPEN_H

//
// Written for this port: what the particles are drawn with. A quad in the world with an image and two colours, prm
// and env, whose parts the emitter's block says; sometimes with a second image on top or with one that bends the
// first.
//
// Whoever changes the look of an emitter while it is drawn (the game's callbacks) asks for it here, too. What is set
// for an emitter lasts until the next one, what is set for a list until the next list. The two colours and the image
// stay until somebody sets others, as the registers of the GameCube's GPU did: some emitters draw with what the one
// before them left.
//

#include "JSystem/JGeometry.h"
#include "JSystem/JUtility/JUTTexture.h"
#include "dolphin/gx/GXStruct.h"
#include "dolphin/mtx/mtx.h"
#include "port/texels.hpp"
#include "render/render.hpp"

class JPABaseShape;

class JPAPen {
public:
    typedef JGeometry::TVec3<f32> Place;     // In the world, counted from render::origin()

    // Corner after corner around it. The diagonal that cuts it into two triangles goes from the first to the third.
    struct Quad {
        Place place[4];
        render::Movement way[4];             // How each corner came there since the step before
        f32 coord[4][2];
    };
    static void drawQuad(const Quad&);
    static bool draws();                     // Whether drawQuad() would draw anything in the look and colour that are set

    // What the last step drew, for the diagnosis: particles asked for, those left out because neither picture shows
    // them, quads and the cells of bent ones.
    struct Tally { u32 particles, unseen, quads, cells; };
    static Tally sTally;

    // Rows of three or two points each, joined to one surface. The image goes across it from s = 0 to 1 with three
    // points, and from 1 to 0 with two, the right one first. The same picture as quads between each
    // pair of rows, but what two of them share is worked out once, and what no picture shows is left out.
    // `step` is how far t goes from one row to the next, `rows` how many will come at most.
    // Some emitters draw their particles twice, first only their depth. again() draws the sheet that has been made for
    // `whose` in this step a second time in the look that is set now; `number` tells two sheets of an emitter apart.
    class Sheet {
    public:
        Sheet(u32 points, u32 rows, f32 step, const void* whose, u32 number = 0);
        ~Sheet() { flush(); }
        static bool again(const void* whose, u32 number = 0);
        void add(const Place* place, const Place* moved, f32 t);

    private:
        struct Row {
            Place place[3], moved[3];
            render::Movement way[3];
            f32 t;
            f32 reach;                       // How far its points are from the second one, now or halfway
        };
        enum { Most_Across = 9, Most_Lines = 64 };
        void flush();
        void measure(Row& row) const;
        bool isUnseen(const Row& a, const Row& b) const;
        s32 putLine(const Row& last, const Row& now, f32 u);
        template <class V> void write(const Row& last, const Row& now, f32 u, V* out) const;

        Row mRow[2];
        u32 mPoints, mNumber;
        u32 mRows;                           // Added so far
        u32 mAlong, mPart, mCells;           // Cells between two rows, from one point of a row to the next, in a row
        u32 mRoom;                           // Lines there is room for
        bool mDraws, mBends;
        f32 mPartV;                          // 1 / mPart
        f32 mS[Most_Across];                 // Of each place across: the image's s
        f32 mScrolled[Most_Across][2];       // and what it adds to the coordinates after the scrolling
        texels::Across mAcross[Most_Across]; // Of the bending image
        const render::Surface* mSurface;
        u8* mVertices;
        u16* mIndices;
        u32 mLines, mIndexCount;
        s32 mLast;                           // Which line the last row is, -1: it has not been written
    };

    // ---- For JPADraw: an emitter, and each of its lists ----
    static void begin(JPABaseShape*);
    // `depthOnly`: only the depth of what is at least as dense as `globalAlpha`. `projected`: the image is a copy of
    // the picture and shows what lies behind the particle.
    static void beginList(JPABaseShape*, bool depthOnly, u8 globalAlpha, bool projected);
    static void endList();
    static u32 list();                       // The number of the list that is drawn: a new one for each
    static void atEnd(void (*last)());       // Called once, when the list is done: for whoever gathers what it draws
    static void setBend(const ResTIMG*, const Mtx23, s8 exponent);
    static void setScroll(const Mtx23);      // For the image's coordinates; NULL: as they are

    // ---- For everybody ----
    static void setPrm(const GXColor&);
    static void setEnv(const GXColor&);
    static const GXColor& getPrm();
    static const render::Surface* surface();                   // All that is set, for the renderer
    static void setImage(const ResTIMG*);
    // Until the next emitter:
    static void setSecondImage(const ResTIMG*);                // Colour and alpha are multiplied by it
    static void setPlainAlpha();                               // The alpha is prm's, whatever the image holds
    static void setBlend(native::Factor source, native::Factor destination);
    static void setLook(const native::Look*);                  // Another way to put the colours together. The first
                                                               // image, the second one, prm in the vertices and env
                                                               // as hand::C1 are there for it.
    static void setBendMatrix(const Mtx23, s8 exponent);
    static void setBendPlace(f32 scaleT, f32 moveT);           // Where the bending image is read: (s, t scale + move)
    // Until the next list:
    static void setNoDepth();                                  // Neither compared nor written
    static void setNothing();                                  // What is drawn is left out
    // Only where the scene has been marked: the marks are set right now and cleared when the list is done.
    struct Mask {
        virtual void set() = 0;
        virtual void clear() = 0;
    };
    static void setMask(Mask*);

    // Room for quads with vertices of another kind, in the look that is set. Their colour is getPrm().
    template <class V> static V* quads(u32 count) { return render::quads<V>(surface(), render::world(), count); }
    template <class V> static V* shared(u32 count, const u16* pattern, u32 indices) { return render::shared<V>(surface(), render::world(), count, pattern, indices); }
};

#endif /* JPAPEN_H */
