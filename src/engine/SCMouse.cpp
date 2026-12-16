//
//  SCMouse.cpp
//  libRealSpace
//
//  Created by Fabien Sanglard on 1/25/2014.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//

#include "SCMouse.h"

const char* const CURSOR_SHAPE_PATH = "..\\..\\DATA\\MOUSE.SHP";

SCMouse::SCMouse() :
  mode(CURSOR)
{
    
}

SCMouse::~SCMouse(){
    
}

void SCMouse::init(void){
    
    AssetManager &asset = AssetManager::instance();
    TreEntry* cursorShape   = asset.GetEntryByName(CURSOR_SHAPE_PATH);
    if (!cursorShape) {
        this->visible = false;
        return;
    }
    PakArchive cursors ;
    cursors.InitFromRAM("MOUSE.SHP",cursorShape->data,cursorShape->size);
    
    RLEShape* shape;
    
    for (int i = 0 ; i < 4; i++) {
        shape = new RLEShape();
        shape->init(cursors.GetEntry(i)->data, cursors.GetEntry(i)->size);
        appearances[i] = shape;
    }
}

void SCMouse::draw(void){
    
    if (! iIsVisible())
        return;
    
    // As the original draws them (front end screenshots compared, out/frontend): the arrow's tip on the mouse
    // position, the visor (11x11) centred on it.
    Point2D cursorPos = this->position;

    //If the mouse is over a clickable button, the current appearance has already been selected.
    if (mode == CURSOR){
        appearances[1]->SetPosition(&cursorPos);
        VGA.getFrameBuffer()->drawShape(appearances[1]);
    }

    if (mode == VISOR){
        cursorPos.x -= 5;
        cursorPos.y -= 5;
        appearances[0]->SetPosition(&cursorPos);
        VGA.getFrameBuffer()->drawShape(appearances[0]);
        
    }
}

void SCMouse::flushEvents(void){
    for (size_t i = 0 ; i < 3 ; i++) {
        buttons[i].event = MouseButton::NONE;
    }
}
