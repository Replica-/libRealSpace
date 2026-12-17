//
//  SCZone.h
//  libRealSpace
//
//  Created by Rémi LEONARD on 22/08/2024.
//  Copyright (c) 2014 Fabien Sanglard. All rights reserved.
//

#include "SCZone.h"

SCZone::SCZone():
    enabled(true){
        this->label = nullptr;
        this->quad = nullptr;
        this->onclick = nullptr;
        this->dimension = {0,0};
        this->position  = {0,0};
        this->id = 0;
        this->fps = SDL_GetTicks() / 10;
}

SCZone::~SCZone(){
    
}

void SCZone::onAction(void){
    if (this->sprite != nullptr && this->sprite->cliked) {
        this->sprite->active = true;
    } else if (this->onclick != nullptr) {
        if (this->sprite != nullptr) {
            this->onclick(this->sprite->efect, this->sprite->id);
        } else {
            this->onclick(nullptr, this->id);
        }
    }
}

// Requirement list of a clickable sprite, as in the original (OPTTEST 05b3:011B): the result starts true and a latch
// starts clear. op 0 fails when the flag is set and op 1 when it is clear, unless the latch is on; both then clear the
// latch. op 2 turns the latch on when the flag is clear, op 3 when it is set, so a holding op 2/3 waives the next 0/1
// test. Other ops are ignored, and a flag that was never set counts as clear.
bool SCZone::isActive(std::unordered_map<uint8_t, bool> *requierd_flags) {
    if (this->sprite == nullptr || this->sprite->requ == nullptr) {
        this->active = true;
        return this->active;
    }
    auto flagSet = [requierd_flags](uint8_t index) {
        auto found = requierd_flags->find(index);
        return found != requierd_flags->end() && found->second;
    };
    bool result = true;
    bool latch = false;
    for (auto requ_flag : *this->sprite->requ) {
        const bool set = flagSet((uint8_t)requ_flag->value);
        switch (requ_flag->op) {
        case 0:
            if (set && !latch) {
                result = false;
            }
            latch = false;
            break;
        case 1:
            if (!set && !latch) {
                result = false;
            }
            latch = false;
            break;
        case 2:
            if (!set) {
                latch = true;
            }
            break;
        case 3:
            if (set) {
                latch = true;
            }
            break;
        default:
            break;
        }
    }
    this->active = result;
    return this->active;
}
void SCZone::draw(void) {
    if (this->hovered && this->hover_shape != nullptr) {
        this->hover_shape->SetPosition(&this->hover_position);
        VGA.getFrameBuffer()->drawShape(this->hover_shape);
    }
    int fpsupdate = 0;
    fpsupdate = (SDL_GetTicks() / 10) - this->fps > 12;
    if (fpsupdate) {
        this->fps = (SDL_GetTicks() / 10);
    }
    
    if (this->sprite != nullptr) {
        RLEShape *spr_shape = this->sprite->img->GetShape(0);
        Point2D spr_pos = {0,0};
        // image recadrée : son en-tête porte le décalage (gauche ou haut négatif)
        if (spr_shape->leftDist < 0 || spr_shape->topDist < 0) {
            spr_pos = {-spr_shape->leftDist, -spr_shape->topDist};
        }
        if (!this->position_traced) {
            printf("SCZone %d: sprite %d, %zu images, image 0 gauche %d haut %d largeur %d hauteur %d, position (%d, %d), zone (%d, %d) %dx%d\n", this->id, this->sprite->id, this->sprite->img->GetNumImages(), spr_shape->leftDist, spr_shape->topDist, spr_shape->GetWidth(), spr_shape->GetHeight(), spr_pos.x, spr_pos.y, this->position.x, this->position.y, this->dimension.x, this->dimension.y);
            this->position_traced = true;
        }
        
        spr_shape->SetPosition(&spr_pos);
        VGA.getFrameBuffer()->drawShape(spr_shape);
        if (this->sprite->img->GetNumImages() > 1 && this->sprite->frames != nullptr) {
            animatedSprites *s = this->sprite;
            // hover animation (SPRT INFO), as measured in the original's tent: pointed at, the sprite shows
            // idle_last, then counts up a frame a tick to hover_last and holds it; left, it counts down and the idle
            // loop restarts from its start once the frame would reach idle_last + 1 (8 7 6 5, then the loop)
            if (s->hover_last > s->idle_last && fpsupdate) {
                if (this->hovered) {
                    if (s->hover_frame < 0) {
                        s->hover_frame = s->idle_last;
                    } else if (s->hover_frame < s->hover_last) {
                        s->hover_frame++;
                    }
                } else if (s->hover_frame >= 0) {
                    s->hover_frame--;
                    if (s->hover_frame <= s->idle_last + 1) {
                        s->hover_frame = -1;
                        s->frameCounter = 0;
                    }
                }
            }
            int shown = s->hover_frame >= 0 ? s->hover_frame : s->frames->at(s->frameCounter);
            RLEShape *spr_frame = s->img->GetShape(shown);
            spr_frame->SetPosition(&spr_pos);
            VGA.getFrameBuffer()->drawShape(spr_frame);
            if (s->hover_frame < 0) {
                s->frameCounter = (s->frameCounter + fpsupdate) % static_cast<uint8_t>(s->frames->size());
            }

        } else if (this->sprite->img->sequence.size() > 1 && this->sprite->frames == nullptr &&
                    this->sprite->cliked == false) {

            if (this->sprite->frameCounter >= this->sprite->img->sequence.size()) {
                this->sprite->frameCounter = 1;
            }
            RLEShape *spr_frame = this->sprite->img->GetShape(this->sprite->img->sequence[this->sprite->frameCounter]);
            spr_frame->SetPosition(&spr_pos);
            VGA.getFrameBuffer()->drawShape(spr_frame);
            this->sprite->frameCounter += fpsupdate;
        } else if (this->sprite->img->sequence.size() > 1 && this->sprite->frames == nullptr &&
                    this->sprite->cliked == true && this->sprite->frameCounter < this->sprite->img->sequence.size()) {
            RLEShape *spr_frame = this->sprite->img->GetShape(this->sprite->img->sequence[this->sprite->frameCounter]);
            VGA.getFrameBuffer()->drawShape(spr_frame);
            if (this->sprite->active == true) {
                this->sprite->frameCounter += fpsupdate;
                if (this->sprite->frameCounter >= this->sprite->img->sequence.size()-1) {
                    if (this->onclick != nullptr) {
                        this->onclick(this->sprite->efect, this->sprite->id);
                    }
                }
            }
        }
    }
}
void SCZone::drawQuad() {
    if (this->quad != nullptr) {
        VGA.getFrameBuffer()->line(
            this->quad->at(0)->x,
            this->quad->at(0)->y,
            this->quad->at(1)->x,
            this->quad->at(1)->y,
            8
        );
        VGA.getFrameBuffer()->line(
            this->quad->at(1)->x,
            this->quad->at(1)->y,
            this->quad->at(2)->x,
            this->quad->at(2)->y,
            8
        );
        VGA.getFrameBuffer()->line(
            this->quad->at(2)->x,
            this->quad->at(2)->y,
            this->quad->at(3)->x,
            this->quad->at(3)->y,
            8
        );

        VGA.getFrameBuffer()->line(
            this->quad->at(3)->x,
            this->quad->at(3)->y,
            this->quad->at(0)->x,
            this->quad->at(0)->y,
            25
        );
    } else {
        VGA.getFrameBuffer()->rect_slow(
            this->position.x,
            this->position.y,
            this->position.x + this->dimension.x,
            this->position.y + this->dimension.y,
            8
        );
    }
}
