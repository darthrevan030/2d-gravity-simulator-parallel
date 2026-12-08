#ifndef COMMON_VECTOR_HPP
#define COMMON_VECTOR_HPP

namespace common{
    class vec2d{

        public:
         double x;
        double y;
        constexpr vec2d(double x_val=0,double y_val=0):
            x(x_val), y(y_val){

        }

        [[nodiscard]] constexpr double getx() const noexcept{return x;}
        [[nodiscard]] constexpr double gety() const noexcept{return y;}

        constexpr vec2d& setx(double newX) noexcept {
        x = newX;
        return *this;}

        constexpr vec2d& sety(double newY) noexcept {
        y = newY;
        return *this;
    }


    };

}

#endif
