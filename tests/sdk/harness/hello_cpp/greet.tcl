# hefesto-plugin-test: hello-cpp's command result and a refused call.
expect_result {hi ada} {hellocpp::greet -name ada}
expect_error PLUGIN-CMD-002 {hellocpp::greet -name}
